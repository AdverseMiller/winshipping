#!/usr/bin/env python3
"""Observe the target's title-local MAC-hook counters without reading MAC bytes."""

import argparse
from dataclasses import dataclass
from datetime import datetime, timezone
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import sys
import time


REPO_ROOT = Path(__file__).resolve().parents[1]
TITLE_ID = "CUSA07022"
CONTENT_ID = "UP1477-CUSA07022_00-FORTNITETESTING1"
COUNTER_NAMES = ("calls", "replacements", "ebootCalls", "ebootReplacements", "eosCalls", "eosReplacements")
COUNTER_SYMBOL = re.compile(r"^\s*\d+:\s+([0-9a-fA-F]+)\s+(\d+)\s+OBJECT\s+LOCAL\s+DEFAULT\s+\d+\s+Winshipping::Ps4::Agent::\(anonymous namespace\)::([A-Za-z]+)\s*$")
LOAD_SYMBOL = re.compile(r"^\s*\d+:\s+([0-9a-fA-F]+)\s+(\d+)\s+FUNC\s+GLOBAL\s+DEFAULT\s+\d+\s+plugin_load\s*$")
MODULE_NAME = re.compile(r"^winshipping-headless-agent-[0-9a-f]{12}\.prx$")
FINGERPRINT_BYTES = 32


@dataclass(frozen=True)
class LoadSegment:
    offset: int
    address: int
    file_size: int
    memory_size: int
    flags: int


@dataclass(frozen=True)
class AgentLayout:
    segments: tuple[LoadSegment, ...]
    counters: dict[str, int]
    fingerprint_address: int
    fingerprint: bytes


@dataclass(frozen=True)
class Snapshot:
    pid: int
    version: str
    values: tuple[int, ...]


def parse_symbols(output: str) -> tuple[dict[str, int], int]:
    found = {name: set() for name in COUNTER_NAMES}
    loads = set()
    for line in output.splitlines():
        match = COUNTER_SYMBOL.fullmatch(line)
        if match and match.group(3) in found: found[match.group(3)].add((int(match.group(1), 16), int(match.group(2))))
        match = LOAD_SYMBOL.fullmatch(line)
        if match: loads.add((int(match.group(1), 16), int(match.group(2))))
    if any(len(found[name]) != 1 or next(iter(found[name]))[1] != 8 for name in COUNTER_NAMES): raise ValueError("agent ELF is missing one or more unique eight-byte MAC counters")
    if len(loads) != 1 or next(iter(loads))[1] < FINGERPRINT_BYTES: raise ValueError("agent ELF has no unique plugin_load fingerprint")
    counters = {name: next(iter(found[name]))[0] for name in COUNTER_NAMES}
    if len(set(counters.values())) != len(COUNTER_NAMES): raise ValueError("agent ELF has overlapping MAC counters")
    ordered = sorted(counters.values())
    if any(right < left + 8 for left, right in zip(ordered, ordered[1:])): raise ValueError("agent ELF has overlapping MAC counters")
    return counters, next(iter(loads))[0]


def parse_segments(contents: bytes) -> tuple[LoadSegment, ...]:
    if len(contents) < 64 or contents[:6] != b"\x7fELF\x02\x01": raise ValueError("expected a little-endian ELF64 agent")
    header = struct.unpack_from("<HHIQQQIHHHHHH", contents, 16)
    if header[0] != 3 or header[1] != 62 or header[8] != 56 or header[9] < 1: raise ValueError("expected a linked x86-64 shared ELF")
    offset, count = header[4], header[9]
    if count > 64 or offset > len(contents) or count > (len(contents) - offset) // 56: raise ValueError("agent ELF program headers are invalid")
    segments = []
    for index in range(count):
        kind, flags, file_offset, address, _, file_size, memory_size, _ = struct.unpack_from("<IIQQQQQQ", contents, offset + index * 56)
        if kind != 1: continue
        if file_offset > len(contents) or file_size > len(contents) - file_offset or memory_size < file_size: raise ValueError("agent ELF has an invalid load segment")
        segments.append(LoadSegment(file_offset, address, file_size, memory_size, flags))
    if len([segment for segment in segments if segment.address == 0 and segment.flags & 1]) != 1: raise ValueError("agent ELF has no unique zero-based executable segment")
    return tuple(segments)


def layout_from_elf(elf: Path) -> AgentLayout:
    contents = elf.read_bytes()
    segments = parse_segments(contents)
    symbols = subprocess.run(("readelf", "-Ws", str(elf)), check=True, capture_output=True, text=True).stdout
    demangled = subprocess.run(("c++filt", "-n"), input=symbols, check=True, capture_output=True, text=True).stdout
    counters, plugin_load = parse_symbols(demangled)
    for name, offset in counters.items():
        if not any(segment.flags & 2 and segment.address <= offset and offset + 8 <= segment.address + segment.memory_size for segment in segments): raise ValueError(f"{name} is outside writable agent data")
    matching = [segment for segment in segments if segment.flags & 1 and segment.address <= plugin_load and plugin_load + FINGERPRINT_BYTES <= segment.address + segment.file_size]
    if len(matching) != 1: raise ValueError("plugin_load fingerprint is outside executable agent text")
    segment = matching[0]
    file_offset = segment.offset + plugin_load - segment.address
    return AgentLayout(segments, counters, plugin_load, contents[file_offset:file_offset + FINGERPRINT_BYTES])


def module_for_prx(prx: Path) -> str:
    digest = hashlib.sha256(prx.read_bytes()).hexdigest()
    name = f"winshipping-headless-agent-{digest[:12]}.prx"
    if not MODULE_NAME.fullmatch(name): raise ValueError("invalid versioned agent name")
    return name


def validate_identity(foreground: dict, process: dict) -> int:
    pid = foreground.get("pid")
    if not isinstance(pid, int) or pid <= 0 or foreground.get("titleid") != TITLE_ID or foreground.get("contentid") != CONTENT_ID or foreground.get("name") != "eboot.bin": raise ValueError("foreground app is not the expected target title")
    if process.get("pid") != pid or process.get("titleid") != TITLE_ID or process.get("contentid") != CONTENT_ID or process.get("name") != "eboot.bin": raise ValueError("target process identity changed")
    return pid


def locate_agent(maps: list, module_name: str, layout: AgentLayout) -> tuple[int, dict[str, int]]:
    if not MODULE_NAME.fullmatch(module_name): raise ValueError("expected the exact versioned agent PRX name")
    candidates = [entry for entry in maps if entry[4] in (module_name, module_name[:31]) and entry[2] == 0 and entry[3] & 4]
    if len(candidates) != 1: raise ValueError(f"expected one matching agent executable mapping, found {len(candidates)}")
    base = candidates[0][0]
    executable = next(segment for segment in layout.segments if segment.address == 0 and segment.flags & 1)
    if candidates[0][1] - base < executable.memory_size: raise ValueError("agent executable map is shorter than the matching ELF segment")
    addresses = {}
    for name, offset in layout.counters.items():
        address = base + offset
        matches = [entry for entry in maps if entry[4] in (module_name, module_name[:31]) and entry[0] <= address and address + 8 <= entry[1] and entry[3] & 1]
        if len(matches) != 1: raise ValueError(f"{name} has no unique readable agent mapping")
        addresses[name] = address
    ordered = sorted(addresses.values())
    if any(right < left + 8 for left, right in zip(ordered, ordered[1:])): raise ValueError("MAC counter symbols overlap")
    return base, addresses


def validate_values(values: tuple[int, ...]) -> None:
    calls, replacements, game_calls, game_replacements, eos_calls, eos_replacements = values
    if replacements > calls or game_replacements > game_calls or eos_replacements > eos_calls: raise ValueError("MAC counters violate their call bounds")
    if game_calls + eos_calls > calls or game_replacements + eos_replacements > replacements: raise ValueError("MAC module counters exceed totals")


def read_counter_values(client, pid: int, addresses: dict[str, int]) -> tuple[int, ...]:
    values = []
    for name in COUNTER_NAMES:
        data = client.read_memory(pid, addresses[name], 8)
        if len(data) != 8: raise ValueError("short MAC counter read")
        values.append(struct.unpack("<Q", data)[0])
    return tuple(values)


def sample(client, module_name: str, layout: AgentLayout) -> Snapshot:
    before = client.foreground_app()
    if not isinstance(before.get("pid"), int) or before["pid"] <= 0: raise ValueError("target is not in the foreground")
    process = client.process_info(before["pid"])
    pid = validate_identity(before, process)
    maps = client.maps(pid)
    base, addresses = locate_agent(maps, module_name, layout)
    if client.read_memory(pid, base + layout.fingerprint_address, FINGERPRINT_BYTES) != layout.fingerprint: raise ValueError("loaded agent code does not match the selected ELF")
    for attempt in range(3):
        first = read_counter_values(client, pid, addresses)
        values = read_counter_values(client, pid, addresses)
        try:
            validate_values(first)
            validate_values(values)
            if any(now < old for now, old in zip(values, first)): raise ValueError("MAC counters decreased between consistency samples")
            break
        except ValueError:
            if attempt == 2: raise
    after = client.foreground_app()
    if after != before or client.process_info(pid) != process: raise ValueError("target process changed during counter sample")
    return Snapshot(pid, before.get("version", ""), values)


def format_snapshot(snapshot: Snapshot, heartbeat: bool) -> str:
    calls, replacements, game_calls, game_replacements, eos_calls, eos_replacements = snapshot.values
    captured_at = datetime.now(timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z")
    reason = "heartbeat" if heartbeat else "change"
    return f"{captured_at} {reason} pid={snapshot.pid} version={snapshot.version} total={calls}/{replacements} game={game_calls}/{game_replacements} eos={eos_calls}/{eos_replacements} other={calls - game_calls - eos_calls}/{replacements - game_replacements - eos_replacements}"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="PS4 address")
    parser.add_argument("--elf", type=Path, default=REPO_ROOT / "build/ps4-headless-agent/WinshippingHeadlessAgent.elf")
    parser.add_argument("--prx", type=Path, default=REPO_ROOT / "build/ps4-headless-agent/WinshippingHeadlessAgent.prx")
    parser.add_argument("--ps4ctl-src", type=Path, default=Path.home() / "programs/ps4-remote-workflow/src")
    parser.add_argument("--interval", type=float, default=1.0, help="seconds between read-only samples")
    parser.add_argument("--heartbeat", type=float, default=10.0, help="seconds between unchanged-state reports")
    parser.add_argument("--samples", type=int, default=0, help="stop after this many samples; zero runs until interrupted")
    args = parser.parse_args()
    if args.interval < 0.25 or args.interval > 30 or args.heartbeat < args.interval or args.heartbeat > 3600 or args.samples < 0: parser.error("invalid interval, heartbeat, or sample limit")
    layout = layout_from_elf(args.elf)
    module_name = module_for_prx(args.prx)
    sys.path.insert(0, str(args.ps4ctl_src))
    from ps4ctl.debug import DebugClient
    previous = None
    last_report = 0.0
    with DebugClient(args.host) as client:
        for index in range(args.samples or 1 << 62):
            current = sample(client, module_name, layout)
            if previous and current.pid != previous.pid: raise ValueError("target PID changed during monitoring")
            if previous and any(now < old for now, old in zip(current.values, previous.values)): raise ValueError("MAC counters decreased during monitoring")
            elapsed = time.monotonic()
            changed = previous is None or current.values != previous.values
            if changed or elapsed - last_report >= args.heartbeat:
                print(format_snapshot(current, not changed), flush=True)
                last_report = elapsed
            previous = current
            if args.samples and index + 1 >= args.samples: break
            time.sleep(args.interval)


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: pass
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error: raise SystemExit(f"MAC monitor stopped: {error}")
