#!/usr/bin/env python3
"""Offline checks for the read-only PS4 startup DeviceId comparator."""

import hashlib
from pathlib import Path
import sys
import unittest
from unittest.mock import patch


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import ps4_mac_counter_monitor as monitor
import ps4_mac_deviceid_compare as compare


REAL_MAC = bytes.fromhex("02123456789a")
FAKE_MAC = bytes.fromhex("06abcdef0123")


def packed(mac: bytes) -> int:
    return int.from_bytes(mac + b"\0\0", "little")


def device_id(mac: bytes) -> bytes:
    return hashlib.md5(mac.hex().encode("ascii")).hexdigest().encode("ascii")


class FakeFtp:
    def __init__(self, contents: bytes, reported_size: int | None = None):
        self.contents = contents
        self.reported_size = len(contents) if reported_size is None else reported_size
        self.commands = []

    def size(self, path: str) -> int:
        self.commands.append(("SIZE", path))
        return self.reported_size

    def sendcmd(self, command: str) -> str:
        self.commands.append(("MDTM", command))
        return "213 20261201221854"

    def retrbinary(self, command: str, callback, blocksize: int) -> None:
        self.commands.append(("RETR", command))
        for offset in range(0, len(self.contents), 32): callback(self.contents[offset:offset + 32])


class FakeClient:
    def __init__(self, base: int, module: str, offsets: dict[str, int]):
        self.base = base
        self.module = module
        self.offsets = offsets
        self.values = {"hookState": 3, "installedMask": 3, "lastError": 0, "realPacked": packed(REAL_MAC), "replacementPacked": packed(FAKE_MAC), "realValid": 1, "replacementValid": 1}
        self.mapping = [(base + 0x1000, base + 0x2000, 0, 3, module[:31])]
        self.reads = []

    def maps(self, pid: int) -> list:
        if pid != 125: raise AssertionError("wrong process")
        return self.mapping

    def read_memory(self, pid: int, address: int, size: int) -> bytes:
        if pid != 125: raise AssertionError("wrong process")
        self.reads.append((address, size))
        names = [name for name, offset in self.offsets.items() if address == self.base + offset]
        if len(names) != 1 or size != compare.SYMBOL_SIZES[names[0]]: raise AssertionError("unexpected state read")
        return self.values[names[0]].to_bytes(size, "little", signed=names[0] == "lastError")


class DeviceIdCompareTest(unittest.TestCase):
    def setUp(self):
        self.module = "winshipping-headless-agent-123456789abc.prx"
        self.base = 0x80000000
        self.offsets = {name: 0x1100 + index * 16 for index, name in enumerate(compare.SYMBOL_SIZES)}
        self.layout = monitor.AgentLayout((monitor.LoadSegment(0x4000, 0, 0x1000, 0x1000, 5), monitor.LoadSegment(0x5000, 0x1000, 0x1000, 0x2000, 6)), {}, 0x100, b"\x90" * monitor.FINGERPRINT_BYTES)
        self.log = b"LogInit: MachineId=0123456789abcdef0123456789abcdef\nLogInit: DeviceId=" + device_id(REAL_MAC) + b"\n[2026.12.01-22.18.54:471][  0]LogInit: Ready\n"

    def test_symbol_parser_requires_exact_local_state(self):
        lines = [f" {index + 1}: {offset:016x} {compare.SYMBOL_SIZES[name]} OBJECT LOCAL DEFAULT 29 _ZN11Winshipping3Ps45Agent12_GLOBAL__N_1{len(name)}{name}E.0" for index, (name, offset) in enumerate(self.offsets.items())]
        self.assertEqual(compare.parse_symbol_offsets("\n".join(lines), self.layout), self.offsets)
        with self.assertRaises(ValueError): compare.parse_symbol_offsets("\n".join(lines[:-1]), self.layout)
        with self.assertRaises(ValueError): compare.parse_symbol_offsets("\n".join(lines + lines[:1]), self.layout)

    def test_device_id_classifies_real_replacement_and_neither(self):
        self.assertEqual(compare.classify_device_id(device_id(REAL_MAC), packed(REAL_MAC), packed(FAKE_MAC)), (True, False))
        self.assertEqual(compare.classify_device_id(device_id(FAKE_MAC), packed(REAL_MAC), packed(FAKE_MAC)), (False, True))
        self.assertEqual(compare.classify_device_id(b"0" * 32, packed(REAL_MAC), packed(FAKE_MAC)), (False, False))
        with self.assertRaises(ValueError): compare.classify_device_id(b"bad", packed(REAL_MAC), packed(FAKE_MAC))

    def test_log_parser_rejects_missing_or_duplicate_device_id(self):
        self.assertEqual(compare.parse_device_id(self.log), (device_id(REAL_MAC), "2026.12.01-22.18.54:471"))
        with self.assertRaises(ValueError): compare.parse_device_id(self.log + b"LogInit: DeviceId=" + device_id(FAKE_MAC) + b"\n")
        with self.assertRaises(ValueError): compare.parse_device_id(b"[2026.12.01-22.18.54:471]No DeviceId\n")

    def test_log_read_is_bounded_and_in_memory(self):
        ftp = FakeFtp(self.log)
        self.assertEqual(compare.read_bounded_log(ftp, 4096), (self.log, "20261201221854"))
        self.assertEqual([command[0] for command in ftp.commands], ["SIZE", "MDTM", "RETR"])
        with self.assertRaises(ValueError): compare.read_bounded_log(FakeFtp(self.log, 4097), 4096)
        with self.assertRaises(ValueError): compare.read_bounded_log(FakeFtp(self.log * 40, len(self.log)), 4096)

    def test_state_reader_requires_active_hook(self):
        client = FakeClient(self.base, self.module, self.offsets)
        self.assertEqual(compare.read_symbols(client, 125, self.base, client.maps(125), self.module, self.offsets)["realPacked"], packed(REAL_MAC))
        self.assertEqual(len(client.reads), len(compare.SYMBOL_SIZES))
        client.values["hookState"] = 4
        with self.assertRaises(ValueError): compare.read_symbols(client, 125, self.base, client.maps(125), self.module, self.offsets)

    def test_report_contains_no_mac_or_digest(self):
        client = FakeClient(self.base, self.module, self.offsets)
        ftp = FakeFtp(self.log)
        snapshot = monitor.Snapshot(125, compare.EXPECTED_VERSION, (12, 11, 9, 8, 3, 3))
        with patch.object(monitor, "sample", return_value=snapshot), patch.object(monitor, "locate_agent", return_value=(self.base, {})):
            result = compare.compare(client, ftp, self.module, self.layout, self.offsets, 4096)
        self.assertTrue(result["startup_deviceid_matches_real"])
        self.assertFalse(result["startup_deviceid_matches_replacement"])
        self.assertEqual(result["game_replacements"], 8)
        rendered = "\n".join(f"{key}={value}" for key, value in result.items())
        for secret in (REAL_MAC.hex(), FAKE_MAC.hex(), device_id(REAL_MAC).decode(), device_id(FAKE_MAC).decode()): self.assertNotIn(secret, rendered)


if __name__ == "__main__": unittest.main()
