#!/usr/bin/env python3

import importlib.util
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch


TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
SPEC = importlib.util.spec_from_file_location("ps4_scanout_orchestrator", TOOLS / "ps4_scanout_orchestrator.py")
orchestrator = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(orchestrator)


class FakeClient:
    def __init__(self, traces):
        self.traces = iter(traces)
        self.reads = []
        self.maps_result = [(0x800000000, 0x800100000, 0, 5, "winshipping-game.prx"), (0x800100000, 0x800200000, 0, 3, "winshipping-game.prx"), (0x20C0000000, 0x20C8000000, 0, 0x33, "")]

    def read_memory(self, pid, address, length):
        self.reads.append((pid, address, length))
        return next(self.traces)

    def maps(self, pid):
        return self.maps_result


def trace(stage=2, accepted=0, generation=9, address1=0x20C1000000):
    data = bytearray(orchestrator.TRACE_BYTES)
    struct.pack_into("<IIII", data, 0, orchestrator.TRACE_MAGIC, orchestrator.TRACE_VERSION, stage, 90)
    struct.pack_into("<Q", data, 16, 123456)
    struct.pack_into("<I", data, 48, accepted)
    struct.pack_into("<QQ", data, 88, 0x20C0000000, address1)
    struct.pack_into("<IIII", data, 104, 0x4E110300, 0x4E110300, generation, generation)
    return bytes(data)


class OrchestratorTest(unittest.TestCase):
    def test_computes_defined_symbol_offset_from_zero_based_elf(self):
        with tempfile.TemporaryDirectory() as directory:
            elf = Path(directory) / "staged.elf"
            elf.write_bytes(b"ELF fixture")
            outputs = {"-h": "  Type: DYN (Shared object file)\n", "-lW": "  LOAD           0x004000 0x0000000000000000 0x0000000000000000 0x100 0x100 R E 0x4000\n", "-Ws": "  106: 0000000000577018   160 OBJECT  GLOBAL DEFAULT  262 winshipping_ps4_gnm_burst_trace\n"}
            with patch.object(orchestrator, "readelf", side_effect=lambda path, option: outputs[option]):
                self.assertEqual(orchestrator.elf_symbol_offset(elf), 0x577018)

    def test_waits_for_two_stable_registered_surfaces(self):
        client = FakeClient((trace(generation=8), trace(generation=9), trace(generation=9)))
        result = orchestrator.wait_for_stable_surfaces(client, 182, 0x800100100, 0x7F8000, 1.0, poll_seconds=0)
        self.assertEqual(result["generation0"], 9)
        self.assertEqual((result["address0"], result["address1"]), (0x20C0000000, 0x20C1000000))
        self.assertEqual(client.reads, [(182, 0x800100100, orchestrator.TRACE_BYTES)] * 3)

    def test_rejects_surface_generation_change_after_baseline(self):
        client = FakeClient((trace(generation=10),))
        initial = orchestrator.read_trace(FakeClient((trace(generation=9),)), 182, 0x800100100)
        with self.assertRaisesRegex(RuntimeError, "generation changed"):
            orchestrator.wait_for_accepted(client, 182, 0x800100100, initial, 1.0, poll_seconds=0)

    def test_rejects_burst_before_baseline(self):
        client = FakeClient((trace(stage=3, accepted=1),))
        with self.assertRaisesRegex(RuntimeError, "before an uncontaminated baseline"):
            orchestrator.wait_for_stable_surfaces(client, 182, 0x800100100, 0x7F8000, 1.0, poll_seconds=0)


if __name__ == "__main__": unittest.main()
