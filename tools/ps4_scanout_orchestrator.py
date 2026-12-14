#!/usr/bin/env python3
"""Run bounded, read-only PS4 scanout baselines around a staged GNM marker burst.

Start this helper before relaunching the target. It never launches the title,
loads a PRX, changes process memory, or sends a debugger write command. The
current staged ELF must match the mapped winshipping-game.prx if --elf is used.
"""

import argparse
from pathlib import Path
import re
import struct
import subprocess
import sys
import time
import uuid

import ps4_scanout_sampler as sampler


TRACE_BYTES = 128
TRACE_MAGIC = 0x42574E47
TRACE_VERSION = 2
TITLE_ID = "CUSA07022"
PACKAGE_VERSION = "05.28"
PLUGIN_NAME = "winshipping-game.prx"
TRACE_SYMBOL = "winshipping_ps4_gnm_burst_trace"


def readelf(path, *options):
    result = subprocess.run(("readelf", *options, str(path)), capture_output=True, text=True, check=True)
    return result.stdout


def elf_symbol_offset(path, name=TRACE_SYMBOL):
    if not path.is_file(): raise ValueError(f"local ELF does not exist: {path}")
    header = readelf(path, "-h")
    if not re.search(r"^\s*Type:\s+DYN\b", header, re.MULTILINE): raise ValueError("trace ELF must be a position-independent DYN image")
    load_lines = [line.split() for line in readelf(path, "-lW").splitlines() if line.lstrip().startswith("LOAD ")]
    if not load_lines or min(int(parts[2], 16) for parts in load_lines) != 0: raise ValueError("trace ELF must have a zero-based LOAD segment")
    matches = set()
    for line in readelf(path, "-Ws").splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[-1] == name and parts[3] == "OBJECT" and parts[4] == "GLOBAL" and parts[6] != "UND":
            value = int(parts[1], 16)
            size = int(parts[2])
            if size >= TRACE_BYTES: matches.add(value)
    if len(matches) != 1: raise ValueError(f"expected one defined, global {name} of at least {TRACE_BYTES} bytes in {path}, found {len(matches)}")
    return matches.pop()


def plugin_base(maps):
    executable = [(start, end) for start, end, offset, protection, name in maps if Path(name).name == PLUGIN_NAME and protection & 4]
    if len(executable) != 1: return None
    return executable[0][0]


def mapped_readable(maps, address, length, required_name=None):
    return any(start <= address and address + length <= end and protection & 1 and (required_name is None or Path(name).name == required_name) for start, end, offset, protection, name in maps)


def read_trace(client, pid, address):
    data = client.read_memory(pid, address, TRACE_BYTES)
    if len(data) != TRACE_BYTES: raise RuntimeError(f"short burst-trace read at 0x{address:x}")
    magic, version, stage, target_frames = struct.unpack_from("<IIII", data, 0)
    if magic != TRACE_MAGIC or version != TRACE_VERSION: raise RuntimeError(f"unexpected burst trace identity 0x{magic:08x} v{version}")
    if stage > 5: raise RuntimeError(f"invalid burst trace stage {stage}")
    first_eligible_ns, first_attempt_ns, last_accepted_ns = struct.unpack_from("<QQQ", data, 16)
    adapter_calls, retained_pairs, accepted, rewritten, exhausted, delay_passes = struct.unpack_from("<IIIIII", data, 40)
    last_surface, last_fence = struct.unpack_from("<QQ", data, 64)
    last_handle, last_index = struct.unpack_from("<II", data, 80)
    address0, address1 = struct.unpack_from("<QQ", data, 88)
    handle0, handle1, generation0, generation1 = struct.unpack_from("<IIII", data, 104)
    return {"stage": stage, "target_frames": target_frames, "first_eligible_ns": first_eligible_ns, "first_attempt_ns": first_attempt_ns, "last_accepted_ns": last_accepted_ns, "adapter_calls": adapter_calls, "retained_pairs": retained_pairs, "accepted": accepted, "rewritten": rewritten, "exhausted": exhausted, "delay_passes": delay_passes, "last_surface": last_surface, "last_fence": last_fence, "last_handle": last_handle, "last_index": last_index, "address0": address0, "address1": address1, "handle0": handle0, "handle1": handle1, "generation0": generation0, "generation1": generation1}


def same_surfaces(left, right):
    keys = ("address0", "address1", "handle0", "handle1", "generation0", "generation1")
    return all(left[key] == right[key] for key in keys)


def valid_surfaces(trace, length):
    a, b = trace["address0"], trace["address1"]
    return a >= 0x10000 and b >= 0x10000 and a != b and not (a & (sampler.PAGE_BYTES - 1)) and not (b & (sampler.PAGE_BYTES - 1)) and abs(a - b) >= length and trace["handle0"] == trace["handle1"] != 0 and trace["generation0"] == trace["generation1"] != 0


def wait_for_fresh_foreground(client, previous_pid, timeout_seconds, poll_seconds=0.25):
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        app = client.foreground_app()
        pid = app["pid"]
        if pid and pid != previous_pid and app["titleid"] == TITLE_ID:
            if app["version"] and app["version"] != PACKAGE_VERSION: raise RuntimeError(f"unexpected target package version {app['version']}")
            try:
                info = client.process_info(pid)
                if info["name"] == "eboot.bin" and info["titleid"] == TITLE_ID and app["version"] == PACKAGE_VERSION: return pid
            except (OSError, RuntimeError):
                pass
        time.sleep(poll_seconds)
    raise TimeoutError(f"no fresh {TITLE_ID} foreground process after PID {previous_pid} within {timeout_seconds:g} seconds")


def wait_for_plugin(client, pid, timeout_seconds, poll_seconds=0.25):
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        app = client.foreground_app()
        if app["pid"] != pid or app["titleid"] != TITLE_ID: raise RuntimeError("target foreground process changed while waiting for the PRX")
        maps = client.maps(pid)
        base = plugin_base(maps)
        if base: return base, maps
        time.sleep(poll_seconds)
    raise TimeoutError(f"{PLUGIN_NAME} did not map in PID {pid} within {timeout_seconds:g} seconds")


def wait_for_stable_surfaces(client, pid, address, length, timeout_seconds, poll_seconds=0.1):
    deadline = time.monotonic() + timeout_seconds
    previous = None
    while time.monotonic() < deadline:
        trace = read_trace(client, pid, address)
        if trace["stage"] in (3, 4, 5) or trace["accepted"]: raise RuntimeError("burst reached submission or expiration before an uncontaminated baseline")
        if trace["stage"] == 2 and trace["first_eligible_ns"] and valid_surfaces(trace, length):
            maps = client.maps(pid)
            if mapped_readable(maps, trace["address0"], length) and mapped_readable(maps, trace["address1"], length):
                if previous and same_surfaces(previous, trace): return trace
                previous = trace
            else: previous = None
        else: previous = None
        time.sleep(poll_seconds)
    raise TimeoutError(f"stable pair of registered scanout surfaces was not observed within {timeout_seconds:g} seconds")


def wait_for_accepted(client, pid, address, initial, timeout_seconds, poll_seconds=0.1):
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        trace = read_trace(client, pid, address)
        if not same_surfaces(initial, trace): raise RuntimeError("registered scanout surface address or generation changed")
        if trace["accepted"] > 0: return trace
        if trace["stage"] in (4, 5): raise RuntimeError(f"burst ended at stage {trace['stage']} without an accepted submission")
        time.sleep(poll_seconds)
    raise TimeoutError(f"burst trace recorded no accepted submission within {timeout_seconds:g} seconds")


def verify_current(client, pid, trace_address, initial, length):
    app = client.foreground_app()
    if app["pid"] != pid or app["titleid"] != TITLE_ID or app["version"] != PACKAGE_VERSION: raise RuntimeError("target foreground identity changed")
    maps = client.maps(pid)
    if not mapped_readable(maps, trace_address, TRACE_BYTES, PLUGIN_NAME): raise RuntimeError("burst trace is no longer readable in the mapped PRX")
    for address in (initial["address0"], initial["address1"]):
        if not mapped_readable(maps, address, length): raise RuntimeError(f"scanout allocation 0x{address:x} is no longer readable")
    trace = read_trace(client, pid, trace_address)
    if not same_surfaces(initial, trace): raise RuntimeError("registered scanout surface address or generation changed")
    return trace


def phase_args(args, pid, initial, phase, seconds):
    return argparse.Namespace(host=args.host, pid=pid, buffer_a=initial["address0"], buffer_b=initial["address1"], length=args.length, phase=phase, seconds=seconds, output=args.output, raw_dir=args.raw_dir, trace_address=None, trace_timeout=120.0)


def record(output, run_id, event, **fields):
    sampler.append_record(output, {"type": "orchestration", "run_id": run_id, "event": event, "at_utc": sampler.utc_now(), **fields})


def run_phase(args, client_type, pid, initial, run_id, phase, seconds):
    record(args.output, run_id, "phase_start", phase=phase, seconds=seconds)
    result = sampler.run(phase_args(args, pid, initial, phase, seconds), client_type)
    record(args.output, run_id, "phase_end", phase=phase, result=result)
    if result: raise RuntimeError(f"{phase} scanout sampler failed")


def orchestrate(args, client_type):
    if (args.elf is None) == (args.trace_address is None): raise ValueError("supply exactly one of --elf and --trace-address")
    if args.length < sampler.PAGE_BYTES or args.length > sampler.MAX_ALLOCATION_BYTES or args.length & (sampler.PAGE_BYTES - 1): raise ValueError("--length must be a 16 KiB multiple within 16 MiB")
    for seconds in (args.baseline_seconds, args.during_seconds, args.after_seconds):
        if seconds < 5 or seconds > 10: raise ValueError("each phase must last between 5 and 10 seconds")
    for timeout in (args.startup_timeout, args.plugin_timeout, args.surface_timeout, args.burst_timeout):
        if timeout < 1 or timeout > 300: raise ValueError("timeouts must be between 1 and 300 seconds")
    symbol_offset = elf_symbol_offset(args.elf) if args.elf else None
    run_id = uuid.uuid4().hex
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with client_type(args.host, timeout=5) as client:
        previous_pid = args.previous_pid
        if previous_pid is None:
            previous = client.foreground_app()
            previous_pid = previous["pid"] if previous["titleid"] == TITLE_ID else 0
        record(args.output, run_id, "waiting_for_fresh_fortnite", previous_pid=previous_pid)
        pid = wait_for_fresh_foreground(client, previous_pid, args.startup_timeout)
        base, maps = wait_for_plugin(client, pid, args.plugin_timeout)
        trace_address = args.trace_address if args.trace_address is not None else base + symbol_offset
        if not mapped_readable(maps, trace_address, TRACE_BYTES, PLUGIN_NAME): raise RuntimeError(f"trace address 0x{trace_address:x} is outside readable {PLUGIN_NAME} mappings")
        record(args.output, run_id, "plugin_ready", pid=pid, plugin_base=f"0x{base:x}", trace_address=f"0x{trace_address:x}", symbol_offset=f"0x{symbol_offset:x}" if symbol_offset is not None else None)
        initial = wait_for_stable_surfaces(client, pid, trace_address, args.length, args.surface_timeout)
        record(args.output, run_id, "stable_surfaces", trace=initial)
        verify_current(client, pid, trace_address, initial, args.length)
        run_phase(args, client_type, pid, initial, run_id, "baseline", args.baseline_seconds)
        after_baseline = verify_current(client, pid, trace_address, initial, args.length)
        record(args.output, run_id, "baseline_trace", trace=after_baseline, contaminated=after_baseline["accepted"] > 0)
        accepted = wait_for_accepted(client, pid, trace_address, initial, args.burst_timeout)
        record(args.output, run_id, "accepted_submit", trace=accepted)
        verify_current(client, pid, trace_address, initial, args.length)
        run_phase(args, client_type, pid, initial, run_id, "during", args.during_seconds)
        during_end = verify_current(client, pid, trace_address, initial, args.length)
        record(args.output, run_id, "during_trace", trace=during_end)
        run_phase(args, client_type, pid, initial, run_id, "after", args.after_seconds)
        final = verify_current(client, pid, trace_address, initial, args.length)
        record(args.output, run_id, "complete", trace=final)
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="PS4 address")
    parser.add_argument("--previous-pid", type=int, help="old target PID; if omitted, use the current foreground PID and wait for a new one")
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument("--elf", type=Path, help="local ELF matching the staged winshipping-game.prx; derive trace address from its symbol")
    choice.add_argument("--trace-address", type=sampler.parse_integer, help="absolute current PRX burst-trace address")
    parser.add_argument("--length", type=sampler.parse_integer, default=sampler.DEFAULT_ALLOCATION_BYTES, help="current registered buffer allocation length, default 0x7f8000")
    parser.add_argument("--baseline-seconds", type=float, default=5.0)
    parser.add_argument("--during-seconds", type=float, default=8.0)
    parser.add_argument("--after-seconds", type=float, default=5.0)
    parser.add_argument("--startup-timeout", type=float, default=180.0)
    parser.add_argument("--plugin-timeout", type=float, default=60.0)
    parser.add_argument("--surface-timeout", type=float, default=60.0)
    parser.add_argument("--burst-timeout", type=float, default=120.0)
    parser.add_argument("--output", type=Path, required=True, help="append orchestration and scanout JSONL records")
    parser.add_argument("--raw-dir", type=Path, help="also retain raw buffer samples")
    args = parser.parse_args(argv)
    try:
        return orchestrate(args, sampler.load_debug_client())
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"ps4 scanout orchestrator: {error}\n")


if __name__ == "__main__": sys.exit(main())
