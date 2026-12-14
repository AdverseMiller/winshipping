#!/usr/bin/env python3

import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest


MODULE_PATH = Path(__file__).resolve().parents[1] / "tools" / "ps4_scanout_sampler.py"
SPEC = importlib.util.spec_from_file_location("ps4_scanout_sampler", MODULE_PATH)
sampler = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(sampler)


class FakeDebugClient:
    def __init__(self):
        self.calls = []

    def read_memory(self, pid, address, length):
        self.calls.append((pid, address, length))
        return bytes(length)


class FakeBurstTraceClient:
    def __init__(self):
        self.stages = iter(((1, 0), (2, 0), (3, 1)))
        self.calls = []

    def read_memory(self, pid, address, length):
        self.calls.append((pid, address, length))
        data = bytearray(length)
        struct.pack_into("<I", data, 0, sampler.BURST_TRACE_MAGIC)
        struct.pack_into("<I", data, 4, sampler.BURST_TRACE_VERSION)
        stage, accepted = next(self.stages)
        struct.pack_into("<I", data, 8, stage)
        struct.pack_into("<I", data, 48, accepted)
        return data


class ScanoutSamplerTest(unittest.TestCase):
    def test_unordered_saturated_lanes_ignore_alpha_and_track_pages(self):
        pixels = bytearray(2 * sampler.PAGE_BYTES)
        first = 0x3FF
        second = 0x3FF << 10
        third = 0x3FF << 20
        for offset, word in ((0, first), (4, first | (3 << 30)), (8, first | (2 << 30)), (sampler.PAGE_BYTES, second), (sampler.PAGE_BYTES + 4, second | (1 << 30)), (sampler.PAGE_BYTES + 8, third), (sampler.PAGE_BYTES + 12, third | (16 << 10)), (sampler.PAGE_BYTES + 16, first | second | third)):
            struct.pack_into("<I", pixels, offset, word)
        histogram = sampler.SaturatedHistogram()
        histogram.add(pixels[:sampler.PAGE_BYTES], 0)
        histogram.add(pixels[sampler.PAGE_BYTES:], sampler.PAGE_BYTES)
        report = histogram.report()
        self.assertEqual(report["one_hot_count"], 7)
        self.assertEqual(report["lane_counts"], [3, 2, 2])
        self.assertEqual(report["pages_16k"], [{"offset": "0x0", "count": 3}, {"offset": "0x4000", "count": 4}])
        self.assertEqual(report["repeated_colors"], [{"rgb30": "0x000003ff", "count": 3}, {"rgb30": "0x000ffc00", "count": 2}])

    def test_capture_reads_full_allocation_in_bounded_chunks(self):
        client = FakeDebugClient()
        with tempfile.TemporaryDirectory() as directory:
            raw = Path(directory) / "buffer.bin"
            length = 2 * sampler.CHUNK_BYTES + sampler.PAGE_BYTES
            report = sampler.capture_buffer(client, 182, 0x20C0000000, length, raw)
            self.assertEqual(raw.stat().st_size, length)
        self.assertEqual(client.calls, [(182, 0x20C0000000, sampler.CHUNK_BYTES), (182, 0x20C0000000 + sampler.CHUNK_BYTES, sampler.CHUNK_BYTES), (182, 0x20C0000000 + 2 * sampler.CHUNK_BYTES, sampler.PAGE_BYTES)])
        self.assertEqual(report["bytes"], length)
        self.assertEqual(report["one_hot_count"], 0)

    def test_read_only_burst_trigger_starts_after_accepted_submit(self):
        client = FakeBurstTraceClient()
        report = sampler.wait_for_burst_trace(client, 182, 0x800500000, 1.0, poll_seconds=0)
        self.assertEqual(report["stage"], 3)
        self.assertEqual(report["accepted"], 1)
        self.assertEqual(report["rewritten"], 0)
        self.assertEqual(client.calls, [(182, 0x800500000, 64)] * 3)


if __name__ == "__main__": unittest.main()
