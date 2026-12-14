#!/usr/bin/env python3
"""Read target MAC-hook counters and verify the installed entry jump without reading MAC bytes."""

import argparse
import ctypes
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import struct
import subprocess

from ps4ctl.debug import DebugClient


class MacStats(ctypes.LittleEndianStructure):
    _fields_ = [
        ("abi_version", ctypes.c_uint32),
        ("phase", ctypes.c_uint32),
        ("last_error", ctypes.c_int32),
        ("observed_protection", ctypes.c_int32),
        ("calls", ctypes.c_uint64),
        ("replacements", ctypes.c_uint64),
        ("eos_discoveries", ctypes.c_uint64),
        ("eboot_base", ctypes.c_uint64),
        ("eos_base", ctypes.c_uint64),
        ("getter", ctypes.c_uint64),
    ]


def symbol_offset(elf, name, expected_size=None):
    output = subprocess.check_output(["readelf", "-Ws", str(elf)], text=True)
    pattern = rf"^\s*\d+:\s+([0-9a-fA-F]+)\s+(\d+)\s+\w+\s+.*\b{re.escape(name)}\s*$"
    matches = {(int(match.group(1), 16), int(match.group(2))) for match in re.finditer(pattern, output, re.MULTILINE)}
    if len(matches) != 1: raise ValueError(f"expected exactly one {name} symbol")
    offset, size = matches.pop()
    if expected_size is not None and size != expected_size: raise ValueError(f"{name} ABI size mismatch: ELF={size}, reader={expected_size}")
    return offset


def matches_module_name(actual, expected):
    if expected: return actual == expected[:31]
    return actual == "winshipping-mac-hook.prx" or bool(re.fullmatch(r"winshipping-mac-hook-[0-9a-f]{10}", actual))


def read_snapshot(host, elf, module_name=None):
    stats_offset = symbol_offset(elf, "g_winshippingMacStats", ctypes.sizeof(MacStats))
    hook_offset = symbol_offset(elf, "mac_getter_hook")
    with DebugClient(host) as client:
        foreground = client.foreground_app()
        if foreground["titleid"] != "CUSA07022" or foreground["version"] != "05.28" or foreground["pid"] == 0: raise ValueError("expected target CUSA07022 version 05.28 in the foreground")
        pid = foreground["pid"]
        candidates = [(start, name) for start, end, file_offset, protection, name in client.maps(pid) if matches_module_name(name, module_name) and protection & 4]
        if len(candidates) != 1: raise ValueError(f"expected one MAC-hook text mapping, found {len(candidates)}")
        base, module_name = candidates[0]
        stats = MacStats.from_buffer_copy(client.read_memory(pid, base + stats_offset, ctypes.sizeof(MacStats)))
        if stats.abi_version != 1: raise ValueError(f"unexpected MAC-hook ABI version {stats.abi_version}")
        entry = client.read_memory(pid, stats.getter, 8) if stats.getter else b""
        foreground_after = client.foreground_app()
        if foreground_after != foreground: raise ValueError("target process changed during hook inspection")
    patched_entry = len(entry) == 8 and entry[0] == 0xe9 and entry[5:] == b"\x90\x90\x90" and stats.getter + 5 + struct.unpack("<i", entry[1:5])[0] == base + hook_offset
    return {"captured_at": datetime.now(timezone.utc).isoformat(), "pid": pid, "module": module_name, "abi_version": stats.abi_version, "phase": stats.phase, "last_error": stats.last_error, "observed_protection": stats.observed_protection, "calls": stats.calls, "replacements": stats.replacements, "eos_discoveries": stats.eos_discoveries, "patched_entry": patched_entry, "eboot_base": hex(stats.eboot_base), "eos_base": hex(stats.eos_base), "getter": hex(stats.getter)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True)
    parser.add_argument("--elf", type=Path, default=Path(__file__).resolve().parents[4] / "build/ps4-mac-hook/WinshippingMacHook.elf")
    parser.add_argument("--module-name", help="Loaded MAC-hook PRX filename; ps4debug truncates map names to 31 bytes")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = read_snapshot(args.host, args.elf, args.module_name)
    rendered = json.dumps(result, indent=2) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered)
    print(rendered, end="")


if __name__ == "__main__": main()
