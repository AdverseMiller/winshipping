#!/usr/bin/env python3
"""Offline checks for the read-only PS4 MAC counter monitor."""

import importlib.util
from pathlib import Path
import struct
import unittest


MODULE_PATH = Path(__file__).resolve().parents[1] / "tools/ps4_mac_counter_monitor.py"
SPEC = importlib.util.spec_from_file_location("ps4_mac_counter_monitor", MODULE_PATH)
MONITOR = importlib.util.module_from_spec(SPEC)
import sys
sys.modules[SPEC.name] = MONITOR
SPEC.loader.exec_module(MONITOR)


class FakeClient:
    def __init__(self, layout, module):
        self.pid = 109
        self.module = module
        self.base = 0x80000000
        self.foreground = {"pid": self.pid, "titleid": MONITOR.TITLE_ID, "contentid": MONITOR.CONTENT_ID, "name": "eboot.bin", "version": "05.28"}
        self.process = {"pid": self.pid, "titleid": MONITOR.TITLE_ID, "contentid": MONITOR.CONTENT_ID, "name": "eboot.bin", "path": "/app0/eboot.bin"}
        self.mapping = [(self.base, self.base + 0x1000, 0, 5, module[:31]), (self.base + 0x1000, self.base + 0x3000, 0, 3, module[:31])]
        self.reads = []
        self.memory = {self.base + layout.fingerprint_address: layout.fingerprint}
        for index, name in enumerate(MONITOR.COUNTER_NAMES): self.memory[self.base + layout.counters[name]] = struct.pack("<Q", (12, 9, 7, 6, 5, 3)[index])

    def foreground_app(self):
        return self.foreground.copy()

    def process_info(self, pid):
        if pid != self.pid: raise AssertionError("wrong process")
        return self.process.copy()

    def maps(self, pid):
        if pid != self.pid: raise AssertionError("wrong process")
        return list(self.mapping)

    def read_memory(self, pid, address, length):
        if pid != self.pid: raise AssertionError("wrong process")
        self.reads.append((address, length))
        if address in self.memory and len(self.memory[address]) == length: return self.memory[address]
        raise AssertionError("unexpected read address or length")


class MacCounterMonitorTest(unittest.TestCase):
    def setUp(self):
        self.module = "winshipping-headless-agent-123456789abc.prx"
        counters = {name: 0x1100 + index * 8 for index, name in enumerate(MONITOR.COUNTER_NAMES)}
        counters["calls"], counters["replacements"] = counters["replacements"], counters["calls"]
        segments = (MONITOR.LoadSegment(0x4000, 0, 0x1000, 0x1000, 5), MONITOR.LoadSegment(0x5000, 0x1000, 0x1000, 0x2000, 6))
        self.layout = MONITOR.AgentLayout(segments, counters, 0x100, b"\x90" * MONITOR.FINGERPRINT_BYTES)

    def test_symbol_parser_requires_unique_sized_counters(self):
        entries = [f" {index + 1}: {0x1100 + index * 8:016x} 8 OBJECT LOCAL DEFAULT 29 Winshipping::Ps4::Agent::(anonymous namespace)::{name}" for index, name in enumerate(MONITOR.COUNTER_NAMES)]
        entries.append(" 100: 0000000000000200 74 FUNC GLOBAL DEFAULT 1 plugin_load")
        counters, plugin_load = MONITOR.parse_symbols("\n".join(entries))
        self.assertEqual(counters["eosReplacements"], 0x1128)
        self.assertEqual(plugin_load, 0x200)
        with self.assertRaises(ValueError): MONITOR.parse_symbols("\n".join(entries[:-2] + entries[-1:]))

    def test_live_sample_reads_only_code_and_six_counters_twice(self):
        client = FakeClient(self.layout, self.module)
        snapshot = MONITOR.sample(client, self.module, self.layout)
        self.assertEqual(snapshot.values, (12, 9, 7, 6, 5, 3))
        self.assertEqual(len(client.reads), 1 + 2 * len(MONITOR.COUNTER_NAMES))
        self.assertEqual(client.reads[0][1], MONITOR.FINGERPRINT_BYTES)
        self.assertEqual({length for _, length in client.reads[1:]}, {8})
        self.assertEqual({address for address, _ in client.reads[1:]}, {client.base + self.layout.counters[name] for name in MONITOR.COUNTER_NAMES})
        self.assertIn("game=7/6 eos=5/3", MONITOR.format_snapshot(snapshot, False))

    def test_title_and_code_mismatch_fail_closed(self):
        client = FakeClient(self.layout, self.module)
        client.foreground["contentid"] = "other-title"
        with self.assertRaises(ValueError): MONITOR.sample(client, self.module, self.layout)
        client.foreground["contentid"] = MONITOR.CONTENT_ID
        client.memory[client.base + self.layout.fingerprint_address] = b"\xcc" * MONITOR.FINGERPRINT_BYTES
        with self.assertRaises(ValueError): MONITOR.sample(client, self.module, self.layout)

    def test_noncontiguous_symbols_read_only_the_six_counters(self):
        counters = self.layout.counters.copy()
        counters["eosReplacements"] += 0x20
        layout = MONITOR.AgentLayout(self.layout.segments, counters, self.layout.fingerprint_address, self.layout.fingerprint)
        client = FakeClient(layout, self.module)
        self.assertEqual(MONITOR.sample(client, self.module, layout).values, (12, 9, 7, 6, 5, 3))
        self.assertEqual({address for address, _ in client.reads[1:]}, {client.base + counters[name] for name in MONITOR.COUNTER_NAMES})
        self.assertEqual({length for _, length in client.reads[1:]}, {8})

    def test_second_consistency_sample_observes_counter_increment(self):
        class AdvancingClient(FakeClient):
            def read_memory(self, pid, address, length):
                data = super().read_memory(pid, address, length)
                if len(self.reads) == 7:
                    self.memory[self.base + self.layout.counters["calls"]] = struct.pack("<Q", 13)
                    self.memory[self.base + self.layout.counters["ebootCalls"]] = struct.pack("<Q", 8)
                return data

        client = AdvancingClient(self.layout, self.module)
        client.layout = self.layout
        self.assertEqual(MONITOR.sample(client, self.module, self.layout).values, (13, 9, 8, 6, 5, 3))

    def test_overlapping_symbols_rejected_before_memory_reads(self):
        counters = self.layout.counters.copy()
        counters["eosReplacements"] = counters["eosCalls"] + 4
        layout = MONITOR.AgentLayout(self.layout.segments, counters, self.layout.fingerprint_address, self.layout.fingerprint)
        client = FakeClient(layout, self.module)
        with self.assertRaisesRegex(ValueError, "overlap"): MONITOR.sample(client, self.module, layout)
        self.assertEqual(client.reads, [])

    def test_counter_bounds_reject_misparsed_data(self):
        with self.assertRaises(ValueError): MONITOR.validate_values((1, 2, 0, 0, 0, 0))
        with self.assertRaises(ValueError): MONITOR.validate_values((3, 2, 2, 1, 2, 1))


if __name__ == "__main__": unittest.main()
