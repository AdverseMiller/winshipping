#!/usr/bin/env python3
"""Offline checks for the read-only PS4 MAC nonreplacement reason probe."""

from pathlib import Path
import sys
import unittest
from unittest.mock import patch


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import ps4_mac_counter_monitor as monitor
import ps4_mac_reason_probe as probe


class FakeClient:
    def __init__(self, base: int, module: str, offsets: dict[str, int], values: dict[str, int]):
        self.base = base
        self.module = module
        self.offsets = offsets
        self.values = values
        self.reads = []
        self.mapping = [(base + 0x1000, base + 0x3000, 0, 3, module[:31])]

    def maps(self, pid: int) -> list:
        if pid != 168: raise AssertionError("wrong process")
        return self.mapping

    def read_memory(self, pid: int, address: int, size: int) -> bytes:
        if pid != 168: raise AssertionError("wrong process")
        self.reads.append((address, size))
        names = [name for name, offset in self.offsets.items() if address == self.base + offset]
        if len(names) != 1 or size != probe.REASON_SIZES[names[0]]: raise AssertionError("unexpected read")
        return self.values[names[0]].to_bytes(size, "little")


class MacReasonProbeTest(unittest.TestCase):
    def setUp(self):
        self.module = "winshipping-headless-agent-123456789abc.prx"
        self.base = 0x80000000
        self.offsets = {name: 0x1100 + index * 16 for index, name in enumerate(probe.REASON_SIZES)}
        self.layout = monitor.AgentLayout((monitor.LoadSegment(0x4000, 0, 0x1000, 0x1000, 5), monitor.LoadSegment(0x5000, 0x1000, 0x1000, 0x2000, 6)), {}, 0x100, b"\x90" * monitor.FINGERPRINT_BYTES)
        self.values = {name: 0 for name in probe.REASON_SIZES}

    def test_symbol_parser_requires_unique_sized_writable_symbols(self):
        entries = [f" {index + 1}: {offset:016x} {probe.REASON_SIZES[name]} OBJECT LOCAL DEFAULT 29 Winshipping::Ps4::Agent::(anonymous namespace)::{name}" for index, (name, offset) in enumerate(self.offsets.items())]
        self.assertEqual(probe.parse_reason_symbols("\n".join(entries), self.layout), self.offsets)
        with self.assertRaises(ValueError): probe.parse_reason_symbols("\n".join(entries[:-1]), self.layout)
        with self.assertRaises(ValueError): probe.parse_reason_symbols("\n".join(entries + entries[:1]), self.layout)
        with self.assertRaises(ValueError): probe.parse_reason_symbols("\n".join(entries[:-1] + [entries[-1].replace(" 4 OBJECT", " 8 OBJECT")]), self.layout)

    def test_classifier_accounts_for_one_unreplaced_call(self):
        snapshot = monitor.Snapshot(168, "05.28", (9, 8, 9, 8, 0, 0))
        self.values["replacementDisabled"] = 1
        self.values["postInstallDisables"] = 1
        self.values["lastDisableReason"] = 2
        self.values["pinnedUnavailableCount"] = 2
        self.values["pinnedGraceExpiredCount"] = 1
        self.values["pinnedWritableSlotTransientCount"] = 2
        self.values["pinnedMismatchCount"] = 1
        self.values["firstPinnedMismatchReason"] = 7
        self.values["lastPinnedMismatchReason"] = 10
        report = probe.classify_snapshot(snapshot, self.values)
        self.assertEqual(report["unreplaced"], 1)
        self.assertEqual(report["replacement_disabled"], 1)
        self.assertEqual(report["unclassified_inflight"], 0)
        self.assertEqual(report["last_disable_reason"], "discovery-failure")
        self.assertEqual(report["pinned_unavailable"], 2)
        self.assertEqual(report["pinned_mismatch"], 1)
        self.assertEqual(report["pinned_grace_expired"], 1)
        self.assertEqual(report["pinned_writable_slot_transient"], 2)
        self.assertEqual(report["first_pinned_mismatch_reason"], "slot-region")
        self.assertEqual(report["last_pinned_mismatch_reason"], "slot-value")
        self.values["callerOther"] = 1
        with self.assertRaises(ValueError): probe.classify_snapshot(snapshot, self.values)

    def test_reader_rejects_bad_map_and_unknown_disable_reason(self):
        client = FakeClient(self.base, self.module, self.offsets, self.values)
        self.assertEqual(probe.read_reasons(client, 168, self.base, client.maps(168), self.module, self.offsets), self.values)
        self.assertEqual(len(client.reads), len(probe.REASON_SIZES))
        client.values["lastDisableReason"] = 99
        with self.assertRaises(ValueError): probe.read_reasons(client, 168, self.base, client.maps(168), self.module, self.offsets)
        client.values["lastDisableReason"] = 0
        client.values["firstPinnedMismatchReason"] = 99
        with self.assertRaises(ValueError): probe.read_reasons(client, 168, self.base, client.maps(168), self.module, self.offsets)
        client.values["firstPinnedMismatchReason"] = 0
        with self.assertRaises(ValueError): probe.read_reasons(client, 168, self.base, [], self.module, self.offsets)

    def test_sample_reuses_verified_monitor_and_reads_only_reasons(self):
        self.values["originalFailures"] = 1
        client = FakeClient(self.base, self.module, self.offsets, self.values)
        snapshot = monitor.Snapshot(168, "05.28", (9, 8, 9, 8, 0, 0))
        with patch.object(monitor, "sample", return_value=snapshot) as verified, patch.object(monitor, "locate_agent", return_value=(self.base, {})):
            report = probe.sample(client, self.module, self.layout, self.offsets)
        self.assertEqual(verified.call_count, 2)
        self.assertEqual(report["original_failures"], 1)
        self.assertEqual(len(client.reads), 2 * len(probe.REASON_SIZES))
        self.assertEqual({length for _, length in client.reads}, {4, 8})

    def test_sample_retries_a_disable_counter_publication(self):
        class TransitionClient(FakeClient):
            def read_memory(self, pid: int, address: int, size: int) -> bytes:
                data = super().read_memory(pid, address, size)
                if len(self.reads) == len(probe.REASON_SIZES): self.values["postInstallDisables"] = 1
                return data

        self.values["lastDisableReason"] = 2
        client = TransitionClient(self.base, self.module, self.offsets, self.values)
        snapshot = monitor.Snapshot(168, "05.28", (9, 8, 9, 8, 0, 0))
        with patch.object(monitor, "sample", return_value=snapshot), patch.object(monitor, "locate_agent", return_value=(self.base, {})):
            report = probe.sample(client, self.module, self.layout, self.offsets)
        self.assertEqual(report["post_install_disables"], 1)
        self.assertGreaterEqual(len(client.reads), 3 * len(probe.REASON_SIZES))


if __name__ == "__main__": unittest.main()
