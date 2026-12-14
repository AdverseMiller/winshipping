#!/usr/bin/env python3
"""Read two live PS4 VideoOut allocations through ps4debug-NG and count saturated pixels.

The input addresses and allocation length must come from the current title's
registration trace. Neo tiled surfaces are analyzed as unordered physical words;
no pixel coordinates or visible-screen claim can be inferred from these counts.
"""

import argparse
from collections import Counter
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import struct
import sys
import time
import uuid

import numpy as np


CHUNK_BYTES = 1 << 20
PAGE_BYTES = 16 << 10
DEFAULT_ALLOCATION_BYTES = 0x7F8000
MAX_ALLOCATION_BYTES = 0x1000000
MAX_CAPTURE_BYTES = 512 << 20
BURST_TRACE_BYTES = 64
BURST_TRACE_MAGIC = 0x42574E47
BURST_TRACE_VERSION = 2


def parse_integer(value):
    return int(value, 0)


def utc_now():
    return datetime.now(timezone.utc).isoformat(timespec="milliseconds")


def load_debug_client():
    try:
        from ps4ctl.debug import DebugClient
        return DebugClient
    except ModuleNotFoundError as error:
        if error.name not in ("ps4ctl", "ps4ctl.debug"): raise
    sibling_source = Path(__file__).resolve().parents[3] / "ps4-remote-workflow" / "src"
    if not (sibling_source / "ps4ctl" / "debug.py").is_file(): raise RuntimeError("ps4ctl is unavailable; set PYTHONPATH to ps4-remote-workflow/src")
    sys.path.insert(0, str(sibling_source))
    from ps4ctl.debug import DebugClient
    return DebugClient


class SaturatedHistogram:
    def __init__(self):
        self.one_hot_count = 0
        self.lane_counts = [0, 0, 0]
        self.colors = Counter()
        self.pages = Counter()

    def add(self, data, offset):
        if len(data) & 3 or offset & 3: raise ValueError("scanout reads must contain aligned 32-bit words")
        words = np.frombuffer(data, dtype="<u4")
        colors = words & np.uint32(0x3FFFFFFF)
        lanes = (colors & np.uint32(0x3FF), (colors >> np.uint32(10)) & np.uint32(0x3FF), (colors >> np.uint32(20)) & np.uint32(0x3FF))
        masks = tuple((lanes[index] >= 1000) & (lanes[(index + 1) % 3] <= 16) & (lanes[(index + 2) % 3] <= 16) for index in range(3))
        selected = masks[0] | masks[1] | masks[2]
        count = int(np.count_nonzero(selected))
        self.one_hot_count += count
        for index, mask in enumerate(masks): self.lane_counts[index] += int(np.count_nonzero(mask))
        if not count: return
        values, counts = np.unique(colors[selected], return_counts=True)
        self.colors.update({int(value): int(amount) for value, amount in zip(values, counts)})
        page_indices = np.flatnonzero(selected) // (PAGE_BYTES // 4) + offset // PAGE_BYTES
        indices, page_counts = np.unique(page_indices, return_counts=True)
        self.pages.update({int(index): int(amount) for index, amount in zip(indices, page_counts)})

    def report(self):
        repeated = sorted(((color, count) for color, count in self.colors.items() if count >= 2), key=lambda item: (-item[1], item[0]))
        pages = sorted(self.pages.items())
        return {"one_hot_count": self.one_hot_count, "lane_counts": self.lane_counts, "unique_colors": len(self.colors), "repeated_colors": [{"rgb30": f"0x{color:08x}", "count": count} for color, count in repeated], "nonzero_pages": len(pages), "peak_page_count": max(self.pages.values(), default=0), "pages_16k": [{"offset": f"0x{index * PAGE_BYTES:x}", "count": count} for index, count in pages]}


def capture_buffer(client, pid, base, length, raw_path=None):
    histogram = SaturatedHistogram()
    started_utc = utc_now()
    started_ns = time.monotonic_ns()
    raw_file = os.fdopen(os.open(raw_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600), "wb") if raw_path else None
    try:
        for offset in range(0, length, CHUNK_BYTES):
            amount = min(CHUNK_BYTES, length - offset)
            data = client.read_memory(pid, base + offset, amount)
            if len(data) != amount: raise RuntimeError(f"short ps4debug read at 0x{base + offset:x}: {len(data)} of {amount} bytes")
            if raw_file: raw_file.write(data)
            histogram.add(data, offset)
    finally:
        if raw_file: raw_file.close()
    ended_ns = time.monotonic_ns()
    return {"started_utc": started_utc, "ended_utc": utc_now(), "duration_ms": round((ended_ns - started_ns) / 1e6, 3), "bytes": length, **histogram.report()}


def append_record(path, record):
    with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_APPEND | os.O_NOFOLLOW, 0o600), "a", encoding="utf-8") as output:
        output.write(json.dumps(record, separators=(",", ":")) + "\n")
        output.flush()


def wait_for_burst_trace(client, pid, address, timeout_seconds, poll_seconds=0.1):
    deadline_ns = time.monotonic_ns() + int(timeout_seconds * 1e9)
    while time.monotonic_ns() < deadline_ns:
        data = client.read_memory(pid, address, BURST_TRACE_BYTES)
        if len(data) != BURST_TRACE_BYTES: raise RuntimeError(f"short burst-trace read at 0x{address:x}")
        magic, version, stage = struct.unpack_from("<III", data, 0)
        accepted, rewritten = struct.unpack_from("<II", data, 48)
        if magic != BURST_TRACE_MAGIC or version != BURST_TRACE_VERSION: raise RuntimeError(f"unexpected burst-trace identity 0x{magic:08x} v{version}")
        if accepted > 0: return {"address": f"0x{address:x}", "stage": stage, "accepted": accepted, "rewritten": rewritten, "observed_utc": utc_now()}
        remaining = (deadline_ns - time.monotonic_ns()) / 1e9
        if remaining > 0 and poll_seconds: time.sleep(min(poll_seconds, remaining))
    raise TimeoutError(f"burst trace at 0x{address:x} did not record an accepted submit within {timeout_seconds:g} seconds")


def validate_args(args):
    if args.pid < 1: raise ValueError("PID must be positive")
    if args.seconds < 5 or args.seconds > 10: raise ValueError("--seconds must be between 5 and 10")
    if args.length < PAGE_BYTES or args.length > MAX_ALLOCATION_BYTES or args.length & (PAGE_BYTES - 1): raise ValueError("--length must be a 16 KiB multiple, between 16 KiB and 16 MiB")
    for base in (args.buffer_a, args.buffer_b):
        if base < 0x10000 or base & (PAGE_BYTES - 1) or base + args.length > 1 << 48: raise ValueError("buffer bases must be distinct, mapped, 16 KiB-aligned 48-bit addresses")
    if args.buffer_a == args.buffer_b or abs(args.buffer_a - args.buffer_b) < args.length: raise ValueError("buffer allocations must be distinct and nonoverlapping")
    if args.output.exists() and not args.output.is_file(): raise ValueError("--output must be a regular file")
    if args.raw_dir and args.raw_dir.exists() and not args.raw_dir.is_dir(): raise ValueError("--raw-dir must be a directory")
    if args.trace_address is not None and (args.phase != "during" or args.trace_address < 0x10000 or args.trace_address & 3 or args.trace_address + BURST_TRACE_BYTES > 1 << 48): raise ValueError("--trace-address requires phase during and a mapped, 4-byte-aligned 48-bit address")
    if args.trace_timeout < 1 or args.trace_timeout > 120: raise ValueError("--trace-timeout must be between 1 and 120 seconds")


def run(args, client_type):
    validate_args(args)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if args.raw_dir: args.raw_dir.mkdir(parents=True, exist_ok=True)
    run_id = uuid.uuid4().hex
    total_bytes = 0
    completed = 0
    pair = 0
    error = None
    with client_type(args.host, timeout=5) as client:
        trace_event = wait_for_burst_trace(client, args.pid, args.trace_address, args.trace_timeout) if args.trace_address is not None else None
        window_started_utc = utc_now()
        window_started_ns = time.monotonic_ns()
        deadline_ns = window_started_ns + int(args.seconds * 1e9)
        append_record(args.output, {"type": "run", "run_id": run_id, "phase": args.phase, "host": args.host, "pid": args.pid, "buffer_a": f"0x{args.buffer_a:x}", "buffer_b": f"0x{args.buffer_b:x}", "length": args.length, "seconds": args.seconds, "started_utc": window_started_utc, "trace_trigger": trace_event, "note": "unordered physical A2R10G10B10 words; alpha ignored; color counts do not prove display"})
        while time.monotonic_ns() < deadline_ns and total_bytes + args.length <= MAX_CAPTURE_BYTES:
            order = (("a", args.buffer_a), ("b", args.buffer_b)) if pair % 2 == 0 else (("b", args.buffer_b), ("a", args.buffer_a))
            for label, base in order:
                if time.monotonic_ns() >= deadline_ns or total_bytes + args.length > MAX_CAPTURE_BYTES: break
                raw_path = args.raw_dir / f"{run_id}-{args.phase}-{pair:03d}-{label}.bin" if args.raw_dir else None
                try:
                    report = capture_buffer(client, args.pid, base, args.length, raw_path)
                except (OSError, RuntimeError, ValueError) as failure:
                    error = str(failure)
                    append_record(args.output, {"type": "error", "run_id": run_id, "phase": args.phase, "pair": pair, "buffer": label, "address": f"0x{base:x}", "at_utc": utc_now(), "error": error})
                    break
                total_bytes += args.length
                completed += 1
                append_record(args.output, {"type": "sample", "run_id": run_id, "phase": args.phase, "pair": pair, "buffer": label, "address": f"0x{base:x}", "elapsed_start_ms": round((time.monotonic_ns() - window_started_ns) / 1e6 - report["duration_ms"], 3), **report})
            if error: break
            pair += 1
    elapsed = round((time.monotonic_ns() - window_started_ns) / 1e9, 3)
    append_record(args.output, {"type": "end", "run_id": run_id, "phase": args.phase, "completed_buffers": completed, "bytes_read": total_bytes, "elapsed_seconds": elapsed, "byte_cap_reached": total_bytes + args.length > MAX_CAPTURE_BYTES, "error": error, "ended_utc": utc_now()})
    return 1 if error else 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="PS4 address; explicit to avoid accidental console sampling")
    parser.add_argument("--pid", type=int, required=True, help="current target PID")
    parser.add_argument("--buffer-a", type=parse_integer, required=True, help="current first registered buffer base, e.g. 0x20c0000000")
    parser.add_argument("--buffer-b", type=parse_integer, required=True, help="current second registered buffer base")
    parser.add_argument("--length", type=parse_integer, default=DEFAULT_ALLOCATION_BYTES, help="bytes per buffer from current registration, default 0x7f8000")
    parser.add_argument("--phase", choices=("baseline", "during", "after"), required=True, help="label for comparison across repeated invocations")
    parser.add_argument("--seconds", type=float, default=8.0, help="capture window from 5 to 10 seconds")
    parser.add_argument("--output", type=Path, required=True, help="append timestamped JSONL records")
    parser.add_argument("--raw-dir", type=Path, help="also retain each raw buffer sample for offline tile analysis")
    parser.add_argument("--trace-address", type=parse_integer, help="during phase only: wait for an accepted submit in the current PRX's 64-byte burst trace")
    parser.add_argument("--trace-timeout", type=float, default=120.0, help="maximum read-only burst-trace wait, default 120 seconds")
    args = parser.parse_args(argv)
    try:
        return run(args, load_debug_client())
    except (OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f"ps4 scanout sampler: {error}\n")


if __name__ == "__main__": sys.exit(main())
