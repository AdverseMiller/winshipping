#!/usr/bin/env python3
"""Read verified target MAC-hook outcome counters without reading identifiers."""

import argparse
from pathlib import Path
import subprocess
import sys

import ps4_mac_counter_monitor as monitor


REPO_ROOT = Path(__file__).resolve().parents[1]
REASON_SIZES = {"originalFailures": 8, "nullOutputs": 8, "nonzeroInterfaces": 8, "replacementDisabled": 8, "callerOther": 8, "postInstallDisables": 8, "lastDisableReason": 4, "pinnedUnavailableCount": 4, "pinnedMismatchCount": 4, "pinnedGraceExpiredCount": 4, "pinnedWritableSlotTransientCount": 4, "firstPinnedMismatchReason": 4, "lastPinnedMismatchReason": 4}
DISABLE_REASONS = {0: "none", 1: "title-mismatch", 2: "discovery-failure", 3: "identity-collision", 4: "eboot-verification", 5: "install-failure"}
PINNED_MISMATCH_REASONS = {0: "none", 1: "title-base", 2: "rx-witness", 3: "slot-witness", 4: "target-witness", 5: "rx-protection", 6: "rx-name", 7: "slot-region", 8: "slot-protection", 9: "slot-name", 10: "slot-value", 11: "getter-name", 12: "getter-protection", 13: "getter-extent", 14: "getter-fingerprint", 15: "callback-protection", 16: "callback-extent", 17: "current-layout", 18: "query-mismatch"}


def parse_reason_symbols(symbols: str, layout: monitor.AgentLayout) -> dict[str, int]:
    found = {name: [] for name in REASON_SIZES}
    for line in symbols.splitlines():
        match = monitor.COUNTER_SYMBOL.fullmatch(line)
        if not match: continue
        address, size, name = int(match.group(1), 16), int(match.group(2)), match.group(3)
        if name in found and size == REASON_SIZES[name]: found[name].append(address)
    if any(len(found[name]) != 1 for name in found): raise ValueError("agent ELF lacks unique MAC reason symbols")
    offsets = {name: found[name][0] for name in found}
    intervals = sorted((offset, offset + REASON_SIZES[name]) for name, offset in offsets.items())
    if any(right[0] < left[1] for left, right in zip(intervals, intervals[1:])): raise ValueError("MAC reason symbols overlap")
    for name, offset in offsets.items():
        if not any(segment.flags & 2 and segment.address <= offset and offset + REASON_SIZES[name] <= segment.address + segment.memory_size for segment in layout.segments): raise ValueError(f"{name} is outside writable agent data")
    return offsets


def read_reasons(client, pid: int, base: int, maps: list, module_name: str, offsets: dict[str, int]) -> dict[str, int]:
    values = {}
    for name, offset in offsets.items():
        size = REASON_SIZES[name]
        address = base + offset
        matches = [entry for entry in maps if entry[4] in (module_name, module_name[:31]) and entry[0] <= address and address + size <= entry[1] and entry[3] & 1]
        if len(matches) != 1: raise ValueError(f"{name} has no unique readable agent mapping")
        data = client.read_memory(pid, address, size)
        if len(data) != size: raise ValueError(f"short {name} read")
        values[name] = int.from_bytes(data, "little")
    if values["lastDisableReason"] not in DISABLE_REASONS: raise ValueError("unknown post-install disable reason")
    if values["firstPinnedMismatchReason"] not in PINNED_MISMATCH_REASONS or values["lastPinnedMismatchReason"] not in PINNED_MISMATCH_REASONS: raise ValueError("unknown pinned mismatch reason")
    if bool(values["postInstallDisables"]) != bool(values["lastDisableReason"]): raise ValueError("inconsistent post-install disable state")
    return values


def classify_snapshot(snapshot: monitor.Snapshot, reasons: dict[str, int]) -> dict[str, int | str]:
    calls, replacements = snapshot.values[:2]
    if replacements > calls: raise ValueError("replacement count exceeds calls")
    categorized = sum(reasons[name] for name in ("originalFailures", "nullOutputs", "nonzeroInterfaces", "replacementDisabled", "callerOther"))
    if categorized > calls - replacements: raise ValueError("nonreplacement reasons exceed calls")
    return {"pid": snapshot.pid, "version": snapshot.version, "calls": calls, "replacements": replacements, "unreplaced": calls - replacements, "original_failures": reasons["originalFailures"], "null_outputs": reasons["nullOutputs"], "nonzero_interfaces": reasons["nonzeroInterfaces"], "replacement_disabled": reasons["replacementDisabled"], "caller_other": reasons["callerOther"], "unclassified_inflight": calls - replacements - categorized, "post_install_disables": reasons["postInstallDisables"], "last_disable_reason": DISABLE_REASONS[reasons["lastDisableReason"]], "pinned_unavailable": reasons["pinnedUnavailableCount"], "pinned_mismatch": reasons["pinnedMismatchCount"], "pinned_grace_expired": reasons["pinnedGraceExpiredCount"], "pinned_writable_slot_transient": reasons["pinnedWritableSlotTransientCount"], "first_pinned_mismatch_reason": PINNED_MISMATCH_REASONS[reasons["firstPinnedMismatchReason"]], "last_pinned_mismatch_reason": PINNED_MISMATCH_REASONS[reasons["lastPinnedMismatchReason"]]}


def sample(client, module_name: str, layout: monitor.AgentLayout, offsets: dict[str, int]) -> dict[str, int | str]:
    for attempt in range(3):
        before = monitor.sample(client, module_name, layout)
        maps = client.maps(before.pid)
        base, _ = monitor.locate_agent(maps, module_name, layout)
        try:
            first = read_reasons(client, before.pid, base, maps, module_name, offsets)
            second = read_reasons(client, before.pid, base, maps, module_name, offsets)
        except ValueError as error:
            if str(error) == "inconsistent post-install disable state" and attempt < 2: continue
            raise
        after = monitor.sample(client, module_name, layout)
        if before.pid != after.pid or before.version != after.version: raise ValueError("target process changed during reason sample")
        if before.values == after.values and first == second: return classify_snapshot(after, second)
    raise ValueError("MAC counters changed throughout bounded reason sample")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, help="PS4 address")
    parser.add_argument("--elf", type=Path, default=REPO_ROOT / "build/ps4-headless-agent/WinshippingHeadlessAgent.elf")
    parser.add_argument("--prx", type=Path, default=REPO_ROOT / "build/ps4-headless-agent/WinshippingHeadlessAgent.prx")
    parser.add_argument("--ps4ctl-src", type=Path, default=Path.home() / "programs/ps4-remote-workflow/src")
    args = parser.parse_args()
    layout = monitor.layout_from_elf(args.elf)
    module_name = monitor.module_for_prx(args.prx)
    symbols = subprocess.run(("readelf", "-Ws", str(args.elf)), check=True, capture_output=True, text=True).stdout
    demangled = subprocess.run(("c++filt", "-n"), input=symbols, check=True, capture_output=True, text=True).stdout
    offsets = parse_reason_symbols(demangled, layout)
    sys.path.insert(0, str(args.ps4ctl_src))
    from ps4ctl.debug import DebugClient
    with DebugClient(args.host) as client:
        report = sample(client, module_name, layout, offsets)
    for key, value in report.items(): print(f"{key}={value}")


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: pass
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error: raise SystemExit(f"MAC reason probe stopped: {error}")
