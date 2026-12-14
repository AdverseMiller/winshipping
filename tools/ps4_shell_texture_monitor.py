#!/usr/bin/env python3
"""Read a bounded ShellUI texture probe and its PSM heap maps without changing the PS4."""

import argparse
import math
import pathlib
import re
import struct
import subprocess
import tempfile
import time

from ps4_shellui_monitor import ReadOnlyPs4ctl, map_name_matches, parse_elf_segments, parse_info, parse_maps, parse_processes


MAGIC = 0x5753544558543031
STATS_FORMAT = "<4Q4IiI"
STATS_SIZE = struct.calcsize(STATS_FORMAT)
MODULE_PATTERN = re.compile(r"^[A-Za-z0-9_.-]+\.prx$")
STATES = {0: "pending", 1: "running", 2: "complete", 3: "failed"}


def exported_counter(symbols):
    matches = []
    for line in symbols.splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[3:6] == ["OBJECT", "GLOBAL", "DEFAULT"] and parts[-1] == "g_shellTextureDiagStats" and parts[6] != "UND": matches.append((int(parts[1], 16), int(parts[2])))
    if len(matches) != 1 or matches[0][1] != STATS_SIZE: raise ValueError(f"expected one {STATS_SIZE}-byte g_shellTextureDiagStats export")
    return matches[0][0]


def locate_counter(maps, segments, module, offset):
    candidates = [entry for entry in maps if map_name_matches(entry[4], module) and entry[2] & 4 and entry[3] == 0]
    if len(candidates) != 1: raise ValueError(f"expected one executable map for {module}, found {len(candidates)}")
    base = candidates[0][0]
    executable_size = next(size for address, size, flags in segments if address == 0 and flags & 1)
    if candidates[0][1] - base < executable_size: raise ValueError("mapped PRX executable segment is shorter than the linked ELF")
    if not any(address <= offset and offset + STATS_SIZE <= address + size and flags & 2 for address, size, flags in segments): raise ValueError("counter is outside writable ELF data")
    address = base + offset
    if address < base or address > (1 << 64) - STATS_SIZE: raise ValueError("counter address overflow")
    if len([entry for entry in maps if entry[0] <= address and address + STATS_SIZE <= entry[1] and entry[2] & 1]) != 1: raise ValueError("counter has no unique readable process map")
    return base, address


def heap_usage(maps):
    segments = [entry for entry in maps if pathlib.PurePosixPath(entry[4]).name == "ScePsmResourceHeap"]
    return len(segments), sum(end - begin for begin, end, _, _, _ in segments)


def decode_counter(contents):
    if len(contents) != STATS_SIZE: raise ValueError("short texture counter read")
    values = struct.unpack(STATS_FORMAT, contents)
    if values[0] != MAGIC: raise ValueError("texture counter magic does not match this build")
    if values[4] not in STATES: raise ValueError(f"unknown texture probe state {values[4]}")
    return {"state": STATES[values[4]], "updates": values[5], "failures": values[6], "memory_bytes": values[7], "last_result": values[8], "cleanup_pending": values[9], "first_us": values[1], "last_us": values[2], "peak_us": values[3]}


def snapshot(client, module, segments, offset, output):
    pid = parse_processes(client.run("ps"))
    parse_info(client.run("info", str(pid)), pid)
    maps = parse_maps(client.run("maps", str(pid)))
    heap = heap_usage(maps)
    if module is None: return pid, None, None, heap
    base, address = locate_counter(maps, segments, module, offset)
    client.run("dump", str(pid), hex(address), str(STATS_SIZE), str(output))
    counter = decode_counter(output.read_bytes())
    output.unlink()
    if parse_processes(client.run("ps")) != pid: raise ValueError("ShellUI PID changed during sample")
    parse_info(client.run("info", str(pid)), pid)
    next_maps = parse_maps(client.run("maps", str(pid)))
    if locate_counter(next_maps, segments, module, offset) != (base, address): raise ValueError("PRX mapping changed during sample")
    return pid, base, counter, heap


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline-only", action="store_true", help="report ShellUI PSM heap before or after a probe without requiring its PRX")
    parser.add_argument("--elf", type=pathlib.Path, help="linked ELF for the exact staged texture diagnostic")
    parser.add_argument("--module", help="exact versioned diagnostic PRX basename")
    parser.add_argument("--host", help="PS4 host override")
    parser.add_argument("--ps4ctl", default=str(pathlib.Path.home() / "programs/ps4-remote-workflow/ps4ctl"))
    parser.add_argument("--samples", type=int, default=10)
    parser.add_argument("--interval", type=float, default=1.0)
    args = parser.parse_args()
    if args.samples < 1 or args.samples > 120 or not math.isfinite(args.interval) or args.interval < 0.25 or args.interval > 30: parser.error("samples must be 1..120 and interval 0.25..30 seconds")
    if args.baseline_only:
        if args.elf or args.module: parser.error("--baseline-only does not take --elf or --module")
        module = segments = offset = None
    else:
        if not args.elf or not args.module or not MODULE_PATTERN.fullmatch(args.module): parser.error("supply --elf and an exact PRX basename with --module")
        module = args.module
        segments = parse_elf_segments(args.elf.read_bytes())
        symbols = subprocess.run(("readelf", "--dyn-syms", "-W", str(args.elf)), check=True, capture_output=True, text=True, timeout=10).stdout
        offset = exported_counter(symbols)
    client = ReadOnlyPs4ctl(args.ps4ctl, args.host)
    reference = None
    previous = None
    with tempfile.TemporaryDirectory(prefix="winshipping-shell-texture-monitor-") as directory:
        output = pathlib.Path(directory) / "counter.bin"
        for index in range(args.samples):
            started = time.monotonic()
            pid, base, counter, heap = snapshot(client, module, segments, offset, output)
            if reference is None: reference = heap
            delta_count = heap[0] - reference[0]
            delta_bytes = heap[1] - reference[1]
            rate = 0.0 if previous is None or counter is None else (counter["updates"] - previous[0]) / max(started - previous[1], 0.001)
            if counter is None: print(f"sample={index + 1} shell_pid={pid} psm_heap_maps={heap[0]} psm_heap_bytes={heap[1]} delta_maps={delta_count:+d} delta_bytes={delta_bytes:+d}", flush=True)
            else: print(f"sample={index + 1} shell_pid={pid} prx_base={base:#x} state={counter['state']} updates={counter['updates']} update_hz={rate:.1f} failures={counter['failures']} texture_bytes={counter['memory_bytes']} result={counter['last_result']} cleanup_pending={counter['cleanup_pending']} first_us={counter['first_us']} last_us={counter['last_us']} peak_us={counter['peak_us']} psm_heap_maps={heap[0]} psm_heap_bytes={heap[1]} delta_maps={delta_count:+d} delta_bytes={delta_bytes:+d}", flush=True)
            if counter is not None: previous = (counter["updates"], started)
            if index + 1 < args.samples: time.sleep(args.interval)


if __name__ == "__main__": main()
