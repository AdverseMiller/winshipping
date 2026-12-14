#!/usr/bin/env python3
"""Compare a hooked PS4 title's startup DeviceId with its real and replacement MACs without printing identifiers."""

import argparse
from datetime import datetime, timezone
import hashlib
import hmac
from pathlib import Path
import re
import subprocess
import sys

import ps4_mac_counter_monitor as monitor


REPO_ROOT = Path(__file__).resolve().parents[1]
EXPECTED_VERSION = "05.28"
TITLE_LOG = "/mnt/sandbox/CUSA07022_000/temp0/unrealengine.log"
DEFAULT_MAX_LOG_BYTES = 8 * 1024 * 1024
SYMBOL_SIZES = {"hookState": 4, "installedMask": 4, "lastError": 4, "realPacked": 8, "replacementPacked": 8, "realValid": 1, "replacementValid": 1}
SYMBOL_LINE = re.compile(r"^\s*\d+:\s+([0-9a-fA-F]+)\s+(\d+)\s+OBJECT\s+LOCAL\s+DEFAULT\s+\d+\s+_ZN11Winshipping3Ps45Agent12_GLOBAL__N_1(\d+)([A-Za-z]+)E(?:\.\d+)?\s*$")
DEVICE_ID_LINE = re.compile(rb"(?m)^LogInit: DeviceId=([0-9a-fA-F]{32})\r?$")
FIRST_LOG_TIME = re.compile(rb"(?m)^\[(\d{4}\.\d{2}\.\d{2}-\d{2}\.\d{2}\.\d{2}:[0-9]{3})\]")


def parse_symbol_offsets(symbols: str, layout: monitor.AgentLayout) -> dict[str, int]:
    found = {name: [] for name in SYMBOL_SIZES}
    for line in symbols.splitlines():
        match = SYMBOL_LINE.fullmatch(line)
        if not match: continue
        address, size, length, name = int(match.group(1), 16), int(match.group(2)), int(match.group(3)), match.group(4)
        if name in found and length == len(name) and size == SYMBOL_SIZES[name]: found[name].append(address)
    if any(len(found[name]) != 1 for name in found): raise ValueError("agent ELF lacks one or more unique MAC state symbols")
    offsets = {name: found[name][0] for name in found}
    if len(set(offsets.values())) != len(offsets): raise ValueError("MAC state symbols overlap")
    for name, offset in offsets.items():
        if not any(segment.flags & 2 and segment.address <= offset and offset + SYMBOL_SIZES[name] <= segment.address + segment.memory_size for segment in layout.segments): raise ValueError("MAC state symbol lies outside agent data")
    return offsets


def read_symbols(client, pid: int, base: int, maps: list, module_name: str, offsets: dict[str, int]) -> dict[str, int]:
    values = {}
    for name, offset in offsets.items():
        size = SYMBOL_SIZES[name]
        address = base + offset
        matches = [entry for entry in maps if entry[4] in (module_name, module_name[:31]) and entry[0] <= address and address + size <= entry[1] and entry[3] & 1]
        if len(matches) != 1: raise ValueError("MAC state symbol has no unique readable mapping")
        data = client.read_memory(pid, address, size)
        if len(data) != size: raise ValueError("short MAC state read")
        values[name] = int.from_bytes(data, "little", signed=name == "lastError")
    if values["hookState"] != 3 or values["installedMask"] != 3 or values["lastError"] != 0 or values["realValid"] != 1 or values["replacementValid"] != 1: raise ValueError("MAC hook is not fully active with both addresses valid")
    if values["realPacked"] == values["replacementPacked"] or values["realPacked"] >> 48 or values["replacementPacked"] >> 48: raise ValueError("MAC values are equal or malformed")
    return values


def read_bounded_log(ftp, limit: int) -> tuple[bytes, str]:
    size = ftp.size(TITLE_LOG)
    if size <= 0 or size > limit: raise ValueError("title log exceeds the configured read bound")
    modified = ftp.sendcmd("MDTM " + TITLE_LOG)
    if not re.fullmatch(r"213 \d{14}", modified): raise ValueError("title log has no reliable modification time")
    chunks = []
    used = 0
    def append(chunk: bytes) -> None:
        nonlocal used
        used += len(chunk)
        if used > limit: raise ValueError("title log grew beyond the configured read bound")
        chunks.append(chunk)
    ftp.retrbinary("RETR " + TITLE_LOG, append, blocksize=65536)
    contents = b"".join(chunks)
    if len(contents) < size: raise ValueError("title log changed or was truncated during read")
    return contents, modified[4:]


def parse_device_id(contents: bytes) -> tuple[bytes, str]:
    matches = DEVICE_ID_LINE.findall(contents)
    if len(matches) != 1: raise ValueError("title log has no unique 32-hex startup DeviceId")
    stamp = FIRST_LOG_TIME.search(contents)
    if not stamp: raise ValueError("title log has no timestamped startup line")
    return matches[0].lower(), stamp.group(1).decode("ascii")


def classify_device_id(device_id: bytes, real_packed: int, replacement_packed: int) -> tuple[bool, bool]:
    if not re.fullmatch(rb"[0-9a-f]{32}", device_id): raise ValueError("startup DeviceId format is invalid")
    real = real_packed.to_bytes(8, "little")[:6]
    replacement = replacement_packed.to_bytes(8, "little")[:6]
    real_digest = hashlib.md5(real.hex().encode("ascii")).hexdigest().encode("ascii")
    replacement_digest = hashlib.md5(replacement.hex().encode("ascii")).hexdigest().encode("ascii")
    return hmac.compare_digest(device_id, real_digest), hmac.compare_digest(device_id, replacement_digest)


def compare(client, ftp, module_name: str, layout: monitor.AgentLayout, offsets: dict[str, int], limit: int) -> dict[str, object]:
    before = monitor.sample(client, module_name, layout)
    if before.version != EXPECTED_VERSION: raise ValueError("target package version differs from the audited build")
    maps = client.maps(before.pid)
    base, _ = monitor.locate_agent(maps, module_name, layout)
    first = read_symbols(client, before.pid, base, maps, module_name, offsets)
    contents, modified = read_bounded_log(ftp, limit)
    device_id, first_log_time = parse_device_id(contents)
    after = monitor.sample(client, module_name, layout)
    if after.pid != before.pid or after.version != before.version or any(now < old for now, old in zip(after.values, before.values)): raise ValueError("target session changed during comparison")
    last = read_symbols(client, after.pid, base, client.maps(after.pid), module_name, offsets)
    if first != last: raise ValueError("MAC state changed during comparison")
    matches_real, matches_replacement = classify_device_id(device_id, first["realPacked"], first["replacementPacked"])
    return {"captured_at_utc": datetime.now(timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z"), "pid": before.pid, "version": before.version, "agent": module_name, "first_log_time": first_log_time, "log_mdtm_utc": modified, "log_bytes": len(contents), "hook_state": first["hookState"], "hook_mask": first["installedMask"], "hook_error": first["lastError"], "game_calls": after.values[2], "game_replacements": after.values[3], "eos_calls": after.values[4], "eos_replacements": after.values[5], "startup_deviceid_matches_real": matches_real, "startup_deviceid_matches_replacement": matches_replacement}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="PS4 address")
    parser.add_argument("--elf", type=Path, default=REPO_ROOT / "build/ps4-headless-agent/WinshippingHeadlessAgent.elf")
    parser.add_argument("--prx", type=Path, default=REPO_ROOT / "build/ps4-headless-agent/WinshippingHeadlessAgent.prx")
    parser.add_argument("--ps4ctl-src", type=Path, default=Path.home() / "programs/ps4-remote-workflow/src")
    parser.add_argument("--max-log-bytes", type=int, default=DEFAULT_MAX_LOG_BYTES)
    args = parser.parse_args()
    if args.max_log_bytes < 65536 or args.max_log_bytes > 16 * 1024 * 1024: parser.error("max-log-bytes must be between 65536 and 16777216")
    layout = monitor.layout_from_elf(args.elf)
    module_name = monitor.module_for_prx(args.prx)
    symbols = subprocess.run(("readelf", "-Ws", str(args.elf)), check=True, capture_output=True, text=True).stdout
    offsets = parse_symbol_offsets(symbols, layout)
    sys.path.insert(0, str(args.ps4ctl_src))
    from ps4ctl.debug import DebugClient
    from ps4ctl.ftp import connect
    with DebugClient(args.host) as client, connect(args.host) as ftp:
        result = compare(client, ftp, module_name, layout, offsets, args.max_log_bytes)
    for key, value in result.items(): print(f"{key}={value}")


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: pass
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error: raise SystemExit(f"DeviceId comparison stopped: {error}")
