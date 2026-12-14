#!/usr/bin/env python3
"""Read aggregate identity lookup and getter-call counters from the title tracer."""

import argparse
import ctypes
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import subprocess

from ps4ctl.debug import DebugClient


class TraceStats(ctypes.LittleEndianStructure):
    _fields_ = [
        ("abi_version", ctypes.c_uint32),
        ("phase", ctypes.c_uint32),
        ("installed_mask", ctypes.c_uint32),
        ("last_error", ctypes.c_int32),
        ("dlsym_calls", ctypes.c_uint64 * 2),
        ("module_load_calls", ctypes.c_uint64),
        ("lookup_attempts", ctypes.c_uint64 * 4),
        ("lookup_successes", ctypes.c_uint64 * 4),
        ("wrapped_lookups", ctypes.c_uint64 * 3),
        ("getter_calls", ctypes.c_uint64 * 3),
        ("getter_successes", ctypes.c_uint64 * 3),
        ("last_lookup_result", ctypes.c_int32 * 4),
        ("last_getter_result", ctypes.c_int32 * 3),
        ("eboot_base", ctypes.c_uint64),
        ("eos_base", ctypes.c_uint64),
        ("eboot_dlsym_slot", ctypes.c_uint64),
        ("eboot_load_slot", ctypes.c_uint64),
        ("eos_dlsym_slot", ctypes.c_uint64),
        ("original_dlsym", ctypes.c_uint64),
        ("original_load", ctypes.c_uint64),
        ("eos_attached_at_us", ctypes.c_uint64),
    ]


def exported_stats_offset(elf):
    output = subprocess.check_output(["readelf", "-Ws", str(elf)], text=True)
    matches = {(int(match.group(1), 16), int(match.group(2))) for match in re.finditer(r"^\s*\d+:\s+([0-9a-fA-F]+)\s+(\d+)\s+OBJECT\s+.*\bg_identityTraceStats\s*$", output, re.MULTILINE)}
    if len(matches) != 1: raise ValueError("expected exactly one exported tracer stats symbol")
    offset, size = matches.pop()
    if size != ctypes.sizeof(TraceStats): raise ValueError(f"tracer ABI size mismatch: ELF={size}, reader={ctypes.sizeof(TraceStats)}")
    return offset


def read_snapshot(host, elf):
    offset = exported_stats_offset(elf)
    with DebugClient(host) as client:
        foreground = client.foreground_app()
        if foreground["titleid"] != "CUSA07022" or foreground["version"] != "05.28" or foreground["pid"] == 0: raise ValueError("expected target CUSA07022 version 05.28 in the foreground")
        pid = foreground["pid"]
        candidates = [(start, name) for start, end, file_offset, protection, name in client.maps(pid) if name.startswith("winshipping-identity-trace-") and protection & 4]
        if len(candidates) != 1: raise ValueError(f"expected one tracer text mapping, found {len(candidates)}")
        base, module_name = candidates[0]
        data = client.read_memory(pid, base + offset, ctypes.sizeof(TraceStats))
    stats = TraceStats.from_buffer_copy(data)
    if stats.abi_version != 2: raise ValueError(f"unexpected tracer ABI version {stats.abi_version}")
    api_names = ["sceKernelGetOpenPsId", "sceKernelGetIdPs", "sceKernelGetOpenPsIdForSystem", "sceKernelGetHwSerialNumber"]
    lookups = {name: {"attempts": stats.lookup_attempts[index], "successes": stats.lookup_successes[index], "last_result": stats.last_lookup_result[index]} for index, name in enumerate(api_names)}
    for index, name in enumerate(api_names[:3]): lookups[name].update({"wrapped": stats.wrapped_lookups[index], "calls": stats.getter_calls[index], "call_successes": stats.getter_successes[index], "last_call_result": stats.last_getter_result[index]})
    return {"captured_at": datetime.now(timezone.utc).isoformat(), "pid": pid, "module": module_name, "abi_version": stats.abi_version, "phase": stats.phase, "installed_mask": stats.installed_mask, "last_error": stats.last_error, "dlsym_calls": {"eboot": stats.dlsym_calls[0], "eos": stats.dlsym_calls[1]}, "module_load_calls": stats.module_load_calls, "eos_attached_at_us": stats.eos_attached_at_us, "lookups": lookups, "addresses": {"eboot_base": hex(stats.eboot_base), "eos_base": hex(stats.eos_base), "eboot_dlsym_slot": hex(stats.eboot_dlsym_slot), "eboot_load_slot": hex(stats.eboot_load_slot), "eos_dlsym_slot": hex(stats.eos_dlsym_slot), "original_dlsym": hex(stats.original_dlsym), "original_load": hex(stats.original_load)}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="PS4 address")
    parser.add_argument("--elf", type=Path, default=Path(__file__).resolve().parents[4] / "build/ps4-identity-trace/IdentityTrace.elf")
    parser.add_argument("--output", type=Path, help="optional JSON snapshot path")
    args = parser.parse_args()
    snapshot = read_snapshot(args.host, args.elf)
    rendered = json.dumps(snapshot, indent=2) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered)
    print(rendered, end="")


if __name__ == "__main__": main()
