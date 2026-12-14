#!/usr/bin/env python3
"""Load a bounded ShellUI module-handle query and read its result through ps4debug."""

import argparse
import hashlib
import pathlib
import re
import socket
import struct
import subprocess
import time


MAGIC = 0xFFAABBCC
SUCCESS = 0x80000000
PROCESS_LIST = 0xBDAA0001
PROCESS_READ = 0xBDAA0002
PROCESS_MAPS = 0xBDAA0004
PROCESS_INFO = 0xBDAA000A
PROCESS_ELF_RPC = 0xBDAA0010
RESULT_MAGIC = 0x57535148444C3031
RESULT_FORMAT = "<QQQQiiIIQIi"
RESULT_SIZE = struct.calcsize(RESULT_FORMAT)
MAP_ENTRY_SIZE = 58


def receive_exact(connection, length):
    output = bytearray()
    while len(output) < length:
        chunk = connection.recv(length - len(output))
        if not chunk: raise ConnectionError(f"ps4debug closed after {len(output)} of {length} bytes")
        output.extend(chunk)
    return bytes(output)


class DebugConnection:
    def __init__(self, host):
        self.connection = socket.create_connection((host, 744), timeout=8)
        self.connection.settimeout(8)

    def close(self):
        self.connection.close()

    def request(self, command, body=b""):
        self.connection.sendall(struct.pack("<III", MAGIC, command, len(body)) + body)

    def status(self):
        status, = struct.unpack("<I", receive_exact(self.connection, 4))
        if status != SUCCESS: raise RuntimeError(f"ps4debug returned status 0x{status:08x}")

    def processes(self):
        self.request(PROCESS_LIST)
        self.status()
        count, = struct.unpack("<I", receive_exact(self.connection, 4))
        if not 0 < count < 128: raise ValueError(f"unexpected process count: {count}")
        data = receive_exact(self.connection, count * 36)
        return [(struct.unpack_from("<i", data, offset + 32)[0], data[offset:offset + 32].split(b"\0", 1)[0].decode("ascii", "replace")) for offset in range(0, len(data), 36)]

    def process_info(self, pid):
        self.request(PROCESS_INFO, struct.pack("<I", pid))
        self.status()
        data = receive_exact(self.connection, 188)
        return (struct.unpack_from("<i", data)[0], data[4:44].split(b"\0", 1)[0].decode("ascii", "replace"), data[108:124].split(b"\0", 1)[0].decode("ascii", "replace"))

    def maps(self, pid):
        self.request(PROCESS_MAPS, struct.pack("<I", pid))
        self.status()
        count, = struct.unpack("<I", receive_exact(self.connection, 4))
        if not 0 < count < 65536: raise ValueError(f"unexpected memory-map count: {count}")
        data = receive_exact(self.connection, count * MAP_ENTRY_SIZE)
        return [(struct.unpack_from("<QQQH", data, offset + 32), data[offset:offset + 32].split(b"\0", 1)[0].decode("ascii", "replace")) for offset in range(0, len(data), MAP_ENTRY_SIZE)]

    def read_memory(self, pid, address, length):
        self.request(PROCESS_READ, struct.pack("<IQI", pid, address, length))
        self.status()
        return receive_exact(self.connection, length)

    def load_and_run_rpc_elf(self, pid, contents):
        self.request(PROCESS_ELF_RPC, struct.pack("<II", pid, len(contents)))
        self.status()
        self.connection.sendall(contents)
        self.status()
        entry, = struct.unpack("<Q", receive_exact(self.connection, 8))
        if not entry: raise ValueError("RPC ELF returned a null entry")
        return entry


def require_shellui(client, expected_pid, module_name, rx_start, rx_end):
    processes = client.processes()
    if len([pid for pid, name in processes if name == "SceShellUI"]) != 1 or (expected_pid, "SceShellUI") not in processes: raise ValueError("expected exactly one pinned SceShellUI process")
    if client.process_info(expected_pid) != (expected_pid, "SceShellUI", "NPXS20001"): raise ValueError("ShellUI process title identity changed")
    candidates = []
    for raw, name in client.maps(expected_pid):
        start, end, offset, protection = raw
        if offset == 0 and protection & 4 and name == module_name: candidates.append((start, end, protection))
    if candidates != [(rx_start, rx_end, 5)]: raise ValueError("pinned PRX RX mapping is absent, changed, or ambiguous")


def require_query_mapping(client, pid, entry, result):
    if result < entry or result > (1 << 64) - RESULT_SIZE: raise ValueError("query result address is outside the RPC ELF range")
    matches = []
    for raw, name in client.maps(pid):
        start, end, offset, protection = raw
        if start <= entry < end and start <= result and result + RESULT_SIZE <= end and offset == 0 and protection & 7 == 7: matches.append((start, end, name))
    if len(matches) != 1: raise ValueError("RPC ELF entry and result are not in one readable, writable, executable map")


def query_symbol_delta(contents, elf_path):
    if len(contents) < 64 or len(contents) > 65536 or contents[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<HH", contents, 16) != (3, 62): raise ValueError("expected a small x86-64 ELF64 query")
    entry, = struct.unpack_from("<Q", contents, 24)
    symbols = subprocess.run(("nm", "-an", str(elf_path)), check=True, capture_output=True, text=True, timeout=5).stdout
    matches = [line.split() for line in symbols.splitlines() if re.search(r"\bg_shellModuleQueryResult$", line)]
    if len(matches) != 1 or len(matches[0]) != 3 or matches[0][1] != "D": raise ValueError("expected one initialized module-query result symbol")
    symbol = int(matches[0][0], 16)
    if symbol < entry or symbol - entry > 65536: raise ValueError("invalid result offset from RPC entry")
    return symbol - entry


def decode_result(data, rx_start, rx_end):
    if len(data) != RESULT_SIZE: raise ValueError("short module-query result")
    magic, actual_start, actual_end, address, status, handle, matches, count, code_base, code_size, info_status = struct.unpack(RESULT_FORMAT, data)
    if magic != RESULT_MAGIC or (actual_start, actual_end) != (rx_start, rx_end): raise ValueError("module-query result magic or pinned range mismatch")
    if status == 2 and (matches != 1 or handle <= 0 or not rx_start <= address < rx_end or not 0 < count < 512 or code_base != rx_start or not code_size or code_base + code_size > rx_end or not code_base <= address < code_base + code_size or info_status != 0): raise ValueError("successful module query contains inconsistent fields")
    return status, handle, address, matches, count, code_base, code_size, info_status


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True)
    parser.add_argument("--pid", required=True, type=int)
    parser.add_argument("--module", required=True, help="exact ps4debug RX mapping name for the inert or active ShellUI PRX")
    parser.add_argument("--rx-start", required=True, type=lambda value: int(value, 0))
    parser.add_argument("--rx-end", required=True, type=lambda value: int(value, 0))
    parser.add_argument("--elf", required=True, type=pathlib.Path)
    parser.add_argument("--sha256", required=True, help="expected SHA-256 of the exact pinned query ELF")
    args = parser.parse_args()
    if args.pid <= 0 or args.rx_start < 0x10000 or args.rx_end <= args.rx_start: parser.error("invalid pinned PID or RX range")
    if not (re.fullmatch(r"winshipping-shellui-(?:inert-)?[0-9a-f]{10,64}(?:\.prx)?", args.module) or re.fullmatch(r"wsui(?:-menu|-fly|-call)?-[0-9a-f]{8,16}\.prx", args.module)): parser.error("--module must be an exact inert or active ShellUI PRX mapping name")
    contents = args.elf.read_bytes()
    digest = hashlib.sha256(contents).hexdigest()
    if digest != args.sha256.lower(): parser.error("query ELF SHA-256 does not match")
    delta = query_symbol_delta(contents, args.elf)
    client = DebugConnection(args.host)
    try:
        require_shellui(client, args.pid, args.module, args.rx_start, args.rx_end)
        entry = client.load_and_run_rpc_elf(args.pid, contents)
        address = entry + delta
        require_query_mapping(client, args.pid, entry, address)
        deadline = time.monotonic() + 5
        while True:
            status, handle, identity, matches, count, code_base, code_size, info_status = decode_result(client.read_memory(args.pid, address, RESULT_SIZE), args.rx_start, args.rx_end)
            if status not in (0, 1) or time.monotonic() >= deadline: break
            time.sleep(0.1)
        require_query_mapping(client, args.pid, entry, address)
        require_shellui(client, args.pid, args.module, args.rx_start, args.rx_end)
        if status != 2: raise RuntimeError(f"module query did not succeed: status={status} matches={matches} modules={count} identity=0x{identity:x} code=0x{code_base:x}+0x{code_size:x} info_status={info_status}")
        print(f"module_handle={handle} identity=0x{identity:x} code=0x{code_base:x}+0x{code_size:x} query_entry=0x{entry:x} result=0x{address:x} modules={count}")
    finally:
        client.close()


if __name__ == "__main__":
    try: main()
    except (OSError, ConnectionError, ValueError, RuntimeError, subprocess.SubprocessError) as error: raise SystemExit(f"ShellUI module query stopped: {error}")
