#!/usr/bin/env python3
"""Read the Winshipping ShellUI hook counters without changing the console."""

import argparse
import datetime
import math
import pathlib
import re
import struct
import subprocess
import tempfile
import time


MAGIC = 0x57494E5348554931
PROTECTION_MAGIC = 0x575350524F543031
MAX_PROTECTION_MAGIC = 0x57534D50524F5431
STATS_SIZE = 112
STATS_FORMAT = "<9Q5i5I"
PROTECTION_SIZE = 88
PROTECTION_FORMAT = "<7Q8i"
MAX_PROTECTION_SIZE = 64
MAX_PROTECTION_FORMAT = "<4Q8i"
MAP_PATTERN = re.compile(r"^([0-9a-fA-F]{16})-([0-9a-fA-F]{16}) prot=([0-9a-fA-F]+) offset=([0-9a-fA-F]+) (.*)$")
SYMBOL_PATTERN = re.compile(r"^\s*\d+:\s*([0-9a-fA-F]+)\s+(\d+)\s+OBJECT\s+GLOBAL\s+DEFAULT\s+(\S+)\s+g_shellUpdateHookStats\s*$")
WORKER_SYMBOL_PATTERN = re.compile(r"^\s*\d+:\s*([0-9a-fA-F]+)\s+(\d+)\s+OBJECT\s+GLOBAL\s+DEFAULT\s+(\S+)\s+g_shellUpdateWorkerResult\s*$")
PROTECTION_SYMBOL_PATTERN = re.compile(r"^\s*\d+:\s*([0-9a-fA-F]+)\s+(\d+)\s+OBJECT\s+GLOBAL\s+DEFAULT\s+(\S+)\s+g_shellUpdateProtectionTrace\s*$")
MAX_PROTECTION_SYMBOL_PATTERN = re.compile(r"^\s*\d+:\s*([0-9a-fA-F]+)\s+(\d+)\s+OBJECT\s+GLOBAL\s+DEFAULT\s+(\S+)\s+g_shellUpdateMaxProtectionTrace\s*$")
MODULE_PATTERN = re.compile(r"^(?:winshipping-shellui-[A-Za-z0-9_.-]+|winshipping-shell-menu-[0-9a-f]{8,16}|wsui(?:-menu|-fly|-call)?-[0-9a-f]{8,16})\.prx$")
STATES = {0: "inert", 1: "changing", 2: "installed", 3: "restored", 4: "fault"}


def parse_processes(output):
    matches = []
    for line in output.splitlines():
        match = re.fullmatch(r"\s*(\d+)\s+SceShellUI\s*", line)
        if match: matches.append(int(match.group(1)))
    if len(matches) != 1: raise ValueError(f"expected exactly one SceShellUI process, found {len(matches)}")
    return matches[0]


def parse_info(output, pid):
    fields = {}
    for line in output.splitlines():
        key, separator, value = line.partition(":")
        if separator: fields[key.strip()] = value.strip()
    if fields.get("pid") != str(pid) or fields.get("name") != "SceShellUI" or fields.get("titleid") != "NPXS20001": raise ValueError("ShellUI process identity changed or is incomplete")


def parse_maps(output):
    maps = []
    for line in output.splitlines():
        match = MAP_PATTERN.fullmatch(line)
        if not match: raise ValueError(f"unrecognized ps4ctl maps line: {line[:120]}")
        begin, end, protection, offset = (int(value, 16) for value in match.groups()[:4])
        if begin == 0 and end == 0 and protection == 0 and offset == 0 and not match.group(5): continue
        if begin >= end: raise ValueError("invalid memory map extent")
        maps.append((begin, end, protection, offset, match.group(5)))
    if not maps: raise ValueError("empty ShellUI memory map")
    return maps


def parse_elf_segments(contents):
    if len(contents) < 64 or contents[:6] != b"\x7fELF\x02\x01": raise ValueError("expected a little-endian ELF64 file")
    header = struct.unpack_from("<HHIQQQIHHHHHH", contents, 16)
    if header[0] != 3 or header[1] != 62 or header[8] != 56 or header[9] < 1: raise ValueError("expected a linked x86-64 shared ELF")
    offset, count = header[4], header[9]
    if offset > len(contents) or count > (len(contents) - offset) // 56: raise ValueError("ELF program headers are truncated")
    segments = []
    for index in range(count):
        kind, flags, file_offset, address, _, file_size, memory_size, _ = struct.unpack_from("<IIQQQQQQ", contents, offset + index * 56)
        if kind != 1: continue
        if file_offset > len(contents) or file_size > len(contents) - file_offset or memory_size < file_size: raise ValueError("invalid ELF load segment")
        segments.append((address, memory_size, flags))
    if len([segment for segment in segments if segment[0] == 0 and segment[2] & 1]) != 1: raise ValueError("expected one executable ELF segment at virtual address zero")
    return segments


def parse_symbol(output):
    matches = []
    for line in output.splitlines():
        match = SYMBOL_PATTERN.fullmatch(line)
        if match and match.group(3) != "UND": matches.append((int(match.group(1), 16), int(match.group(2))))
    if len(matches) != 1 or matches[0][1] != STATS_SIZE: raise ValueError("expected one exported 112-byte g_shellUpdateHookStats symbol")
    return matches[0][0]


def parse_worker_symbol(output):
    matches = []
    for line in output.splitlines():
        match = WORKER_SYMBOL_PATTERN.fullmatch(line)
        if match and match.group(3) != "UND": matches.append((int(match.group(1), 16), int(match.group(2))))
    if not matches: return None
    if len(matches) != 1 or matches[0][1] != 4: raise ValueError("expected one exported 4-byte g_shellUpdateWorkerResult symbol")
    return matches[0][0]


def parse_protection_symbol(output):
    matches = []
    for line in output.splitlines():
        match = PROTECTION_SYMBOL_PATTERN.fullmatch(line)
        if match and match.group(3) != "UND": matches.append((int(match.group(1), 16), int(match.group(2))))
    if not matches: return None
    if len(matches) != 1 or matches[0][1] != PROTECTION_SIZE: raise ValueError("expected one exported 88-byte g_shellUpdateProtectionTrace symbol")
    return matches[0][0]


def parse_max_protection_symbol(output):
    matches = []
    for line in output.splitlines():
        match = MAX_PROTECTION_SYMBOL_PATTERN.fullmatch(line)
        if match and match.group(3) != "UND": matches.append((int(match.group(1), 16), int(match.group(2))))
    if not matches: return None
    if len(matches) != 1 or matches[0][1] != MAX_PROTECTION_SIZE: raise ValueError("expected one exported 64-byte g_shellUpdateMaxProtectionTrace symbol")
    return matches[0][0]


def map_name_matches(name, module_name):
    basename = pathlib.PurePosixPath(name).name
    if basename == module_name: return True
    if len(name.encode("ascii", "ignore")) not in (31, 32) or len(basename) < 16: return False
    if name.startswith("/") and not name.startswith("/Temp/"): return False
    return module_name.startswith(basename)


def locate_stats(maps, module_name, symbol_offset, segments):
    if not MODULE_PATTERN.fullmatch(module_name): raise ValueError("module must be an exact versioned Winshipping ShellUI PRX basename")
    candidates = [entry for entry in maps if map_name_matches(entry[4], module_name) and entry[2] & 4 and entry[3] == 0]
    if len(candidates) != 1: raise ValueError(f"expected one executable {module_name} map at offset zero, found {len(candidates)}")
    base = candidates[0][0]
    executable_size = next(size for segment_address, size, flags in segments if segment_address == 0 and flags & 1)
    if candidates[0][1] - base < executable_size: raise ValueError("named executable PRX map is shorter than its linked segment")
    if not any(address <= symbol_offset and symbol_offset + STATS_SIZE <= address + size and flags & 2 for address, size, flags in segments): raise ValueError("stats symbol is not in a writable ELF load segment")
    address = base + symbol_offset
    if address < base or address > (1 << 64) - STATS_SIZE: raise ValueError("stats address overflow")
    if len([entry for entry in maps if entry[0] <= address and address + STATS_SIZE <= entry[1] and entry[2] & 1]) != 1: raise ValueError("stats address has no unique readable map")
    return base, address


def locate_worker_result(maps, base, symbol_offset, segments):
    if not any(address <= symbol_offset and symbol_offset + 4 <= address + size and flags & 2 for address, size, flags in segments): raise ValueError("worker result is not in a writable ELF load segment")
    address = base + symbol_offset
    if address < base or address > (1 << 64) - 4: raise ValueError("worker result address overflow")
    if len([entry for entry in maps if entry[0] <= address and address + 4 <= entry[1] and entry[2] & 1]) != 1: raise ValueError("worker result address has no unique readable map")
    return address


def locate_protection_trace(maps, base, symbol_offset, segments):
    if not any(address <= symbol_offset and symbol_offset + PROTECTION_SIZE <= address + size and flags & 2 for address, size, flags in segments): raise ValueError("protection trace is not in a writable ELF load segment")
    address = base + symbol_offset
    if address < base or address > (1 << 64) - PROTECTION_SIZE: raise ValueError("protection trace address overflow")
    if len([entry for entry in maps if entry[0] <= address and address + PROTECTION_SIZE <= entry[1] and entry[2] & 1]) != 1: raise ValueError("protection trace address has no unique readable map")
    return address


def locate_max_protection_trace(maps, base, symbol_offset, segments):
    if not any(address <= symbol_offset and symbol_offset + MAX_PROTECTION_SIZE <= address + size and flags & 2 for address, size, flags in segments): raise ValueError("max-protection trace is not in a writable ELF load segment")
    address = base + symbol_offset
    if address < base or address > (1 << 64) - MAX_PROTECTION_SIZE: raise ValueError("max-protection trace address overflow")
    if len([entry for entry in maps if entry[0] <= address and address + MAX_PROTECTION_SIZE <= entry[1] and entry[2] & 1]) != 1: raise ValueError("max-protection trace address has no unique readable map")
    return address


def decode_stats(contents):
    if len(contents) != STATS_SIZE: raise ValueError("short hook-stats dump")
    values = struct.unpack(STATS_FORMAT, contents)
    if values[0] != MAGIC: raise ValueError("hook-stats magic does not match this PRX")
    state = values[9]
    if state not in STATES: raise ValueError(f"unknown hook state {state}")
    return {"entry": values[1], "original_target": values[2], "callbacks": values[3], "main_callbacks": values[4], "receiver_callbacks": values[5], "last_us": values[6], "max_us": values[7], "ui_thread": values[8], "state": STATES[state], "bitmap_result": values[10], "receiver_result": values[11], "receiver_start_result": values[12], "active_callbacks": values[13], "first_image_attempted": values[14], "main_thread_proof": values[15], "hide_requested": values[16], "ever_hooked": values[17], "ui_callback_depth": values[18]}


def decode_protection_trace(contents):
    if len(contents) != PROTECTION_SIZE: raise ValueError("short protection-trace dump")
    values = struct.unpack(PROTECTION_FORMAT, contents)
    if values[0] != PROTECTION_MAGIC: raise ValueError("protection-trace magic does not match this PRX")
    return {"entry": values[1], "page": values[2], "before_begin": values[3], "before_end": values[4], "after_begin": values[5], "after_end": values[6], "before_status": values[7], "before_protection": values[8], "mprotect_status": values[9], "after_status": values[10], "after_protection": values[11], "restore_status": values[12], "result": values[13]}


def decode_max_protection_trace(contents):
    if len(contents) != MAX_PROTECTION_SIZE: raise ValueError("short max-protection trace dump")
    values = struct.unpack(MAX_PROTECTION_FORMAT, contents)
    if values[0] != MAX_PROTECTION_MAGIC: raise ValueError("max-protection trace magic does not match this PRX")
    return {"entry": values[1], "page": values[2], "observed_target": values[3], "before_protection": values[4], "raise_status": values[5], "raised_query_status": values[6], "raised_protection": values[7], "restore_status": values[8], "restored_query_status": values[9], "restored_protection": values[10], "result": values[11]}


class ReadOnlyPs4ctl:
    def __init__(self, binary, host=None):
        self.binary = binary
        self.host = host

    def run(self, *arguments):
        if not arguments or arguments[0] not in ("ps", "info", "maps", "dump"): raise ValueError("ShellUI monitor accepts only read-only ps4ctl commands")
        command = [self.binary]
        if self.host: command.extend(("--host", self.host))
        command.extend(arguments)
        return subprocess.run(command, check=True, capture_output=True, text=True, timeout=8).stdout


def sample(client, module_name, symbol_offset, segments, output_path, worker_symbol_offset=None, protection_symbol_offset=None, max_protection_symbol_offset=None):
    pid = parse_processes(client.run("ps"))
    parse_info(client.run("info", str(pid)), pid)
    maps = parse_maps(client.run("maps", str(pid)))
    base, address = locate_stats(maps, module_name, symbol_offset, segments)
    client.run("dump", str(pid), hex(address), str(STATS_SIZE), str(output_path))
    contents = output_path.read_bytes()
    output_path.unlink()
    worker_result = None
    if worker_symbol_offset is not None:
        worker_address = locate_worker_result(maps, base, worker_symbol_offset, segments)
        client.run("dump", str(pid), hex(worker_address), "4", str(output_path))
        worker_bytes = output_path.read_bytes()
        output_path.unlink()
        if len(worker_bytes) != 4: raise ValueError("short worker-result dump")
        worker_result, = struct.unpack("<i", worker_bytes)
    protection_trace = None
    if protection_symbol_offset is not None:
        protection_address = locate_protection_trace(maps, base, protection_symbol_offset, segments)
        client.run("dump", str(pid), hex(protection_address), str(PROTECTION_SIZE), str(output_path))
        protection_trace = decode_protection_trace(output_path.read_bytes())
        output_path.unlink()
    max_protection_trace = None
    if max_protection_symbol_offset is not None:
        max_protection_address = locate_max_protection_trace(maps, base, max_protection_symbol_offset, segments)
        client.run("dump", str(pid), hex(max_protection_address), str(MAX_PROTECTION_SIZE), str(output_path))
        max_protection_trace = decode_max_protection_trace(output_path.read_bytes())
        output_path.unlink()
    if parse_processes(client.run("ps")) != pid: raise ValueError("ShellUI PID changed during sample")
    parse_info(client.run("info", str(pid)), pid)
    next_base, next_address = locate_stats(parse_maps(client.run("maps", str(pid))), module_name, symbol_offset, segments)
    if (next_base, next_address) != (base, address): raise ValueError("PRX mapping changed during sample")
    stats = decode_stats(contents)
    stats["worker_result"] = worker_result
    stats["protection_trace"] = protection_trace
    stats["max_protection_trace"] = max_protection_trace
    return pid, base, stats


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", type=pathlib.Path, required=True, help="linked ELF for the exact staged ShellUI PRX")
    parser.add_argument("--module", required=True, help="exact versioned PRX basename in ShellUI's map")
    parser.add_argument("--ps4ctl", default=str(pathlib.Path.home() / "programs/ps4-remote-workflow/ps4ctl"))
    parser.add_argument("--host", help="optional PS4 host override")
    parser.add_argument("--samples", type=int, default=10)
    parser.add_argument("--interval", type=float, default=1.0, help="seconds between samples, minimum 0.25")
    args = parser.parse_args()
    if args.samples < 1 or args.samples > 120 or not math.isfinite(args.interval) or args.interval < 0.25 or args.interval > 30: parser.error("samples must be 1..120 and interval must be 0.25..30 seconds")
    if not MODULE_PATTERN.fullmatch(args.module): parser.error("module must be a versioned Winshipping ShellUI PRX basename")
    segments = parse_elf_segments(args.elf.read_bytes())
    symbol_output = subprocess.run(("readelf", "--dyn-syms", "-W", str(args.elf)), check=True, capture_output=True, text=True, timeout=10).stdout
    symbol_offset = parse_symbol(symbol_output)
    worker_symbol_offset = parse_worker_symbol(symbol_output)
    protection_symbol_offset = parse_protection_symbol(symbol_output)
    max_protection_symbol_offset = parse_max_protection_symbol(symbol_output)
    client = ReadOnlyPs4ctl(args.ps4ctl, args.host)
    previous = None
    with tempfile.TemporaryDirectory(prefix="winshipping-shell-monitor-") as temporary:
        output_path = pathlib.Path(temporary) / "stats.bin"
        for index in range(args.samples):
            started = time.monotonic()
            pid, base, stats = sample(client, args.module, symbol_offset, segments, output_path, worker_symbol_offset, protection_symbol_offset, max_protection_symbol_offset)
            delta = stats["callbacks"] - previous[0] if previous else 0
            seconds = started - previous[1] if previous else 0
            rate = delta / seconds if seconds > 0 else 0
            stamp = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
            trace = stats["protection_trace"]
            protection = f" protect_result={trace['result']} before={trace['before_status']}/0x{trace['before_protection']:x}@0x{trace['before_begin']:x}-0x{trace['before_end']:x} mprotect={trace['mprotect_status']} after={trace['after_status']}/0x{trace['after_protection']:x}@0x{trace['after_begin']:x}-0x{trace['after_end']:x} restore={trace['restore_status']}" if trace else ""
            max_trace = stats["max_protection_trace"]
            max_protection = f" max_result={max_trace['result']} before=0x{max_trace['before_protection']:x} raise={max_trace['raise_status']}/{max_trace['raised_query_status']}/0x{max_trace['raised_protection']:x} restore={max_trace['restore_status']}/{max_trace['restored_query_status']}/0x{max_trace['restored_protection']:x} observed=0x{max_trace['observed_target']:x}" if max_trace else ""
            print(f"{stamp} pid={pid} base=0x{base:x} state={stats['state']} worker={stats['worker_result'] if stats['worker_result'] is not None else 'unavailable'} callbacks={stats['callbacks']} rate={rate:.1f}/s main={stats['main_callbacks']} proof={stats['main_thread_proof']} bitmap={stats['bitmap_result']} receiver_callbacks={stats['receiver_callbacks']} receiver={stats['receiver_result']} receiver_start={stats['receiver_start_result']} ui_last_us={stats['last_us']} ui_max_us={stats['max_us']} active={stats['active_callbacks']} pinned={stats['ever_hooked']}{protection}{max_protection}", flush=True)
            previous = (stats["callbacks"], started)
            if index + 1 < args.samples: time.sleep(max(0, args.interval - (time.monotonic() - started)))


if __name__ == "__main__":
    try: main()
    except (OSError, subprocess.SubprocessError, ValueError) as error: raise SystemExit(f"ShellUI monitor stopped: {error}")
