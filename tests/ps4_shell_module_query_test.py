#!/usr/bin/env python3

import importlib.util
import pathlib
import struct
import tempfile
import types
import unittest
from unittest import mock


SOURCE = pathlib.Path(__file__).resolve().parents[1] / "tools/ps4_shellui_module_query.py"
SPEC = importlib.util.spec_from_file_location("ps4_shellui_module_query", SOURCE)
QUERY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(QUERY)

PID = 42
RX_START = 0x817AB0000
RX_END = 0x817AB8000
INERT_MODULE = "winshipping-shellui-inert-aac9e"
ACTIVE_RX_START = 0x804718000
ACTIVE_RX_END = 0x804720000
ACTIVE_MODULE = "wsui-5ec08e7df34f321d.prx"
QUERY_ENTRY = 0x4000
QUERY_RESULT = QUERY_ENTRY + 0x3F0


class FakeClient:
    def __init__(self, mapped=True, module_name=INERT_MODULE, rx_start=RX_START, rx_end=RX_END):
        self.mapped = mapped
        self.module_name = module_name
        self.rx_start = rx_start
        self.rx_end = rx_end

    def processes(self):
        return [(42, "SceShellUI"), (73, "eboot.bin")]

    def process_info(self, pid):
        return (pid, "SceShellUI", "NPXS20001")

    def maps(self, pid):
        return [((self.rx_start, self.rx_end, 0, 5), self.module_name), ((QUERY_ENTRY, QUERY_ENTRY + 0x4000, 0, 7), "anon:query")] if self.mapped else []


class FakeSocket:
    def __init__(self, responses):
        self.responses = bytearray(responses)
        self.sent = []

    def recv(self, length):
        data = self.responses[:length]
        del self.responses[:length]
        return bytes(data)

    def sendall(self, data):
        self.sent.append(data)


class ShellModuleQueryTest(unittest.TestCase):
    def test_pinned_shellui_and_exact_module_mapping(self):
        QUERY.require_shellui(FakeClient(), PID, INERT_MODULE, RX_START, RX_END)
        QUERY.require_shellui(FakeClient(module_name=ACTIVE_MODULE, rx_start=ACTIVE_RX_START, rx_end=ACTIVE_RX_END), PID, ACTIVE_MODULE, ACTIVE_RX_START, ACTIVE_RX_END)
        with self.assertRaises(ValueError): QUERY.require_shellui(FakeClient(mapped=False), PID, INERT_MODULE, RX_START, RX_END)
        with self.assertRaises(ValueError): QUERY.require_shellui(FakeClient(), 43, INERT_MODULE, RX_START, RX_END)
        with self.assertRaises(ValueError): QUERY.require_shellui(FakeClient(), PID, ACTIVE_MODULE, RX_START, RX_END)
        with self.assertRaises(ValueError): QUERY.require_shellui(FakeClient(), PID, INERT_MODULE, RX_START + 0x4000, RX_END)

    def test_result_decoding_and_consistency(self):
        valid = struct.pack(QUERY.RESULT_FORMAT, QUERY.RESULT_MAGIC, RX_START, RX_END, RX_START + 0x1234, 2, 123, 1, 77, RX_START, RX_END - RX_START, 0)
        self.assertEqual(QUERY.decode_result(valid, RX_START, RX_END), (2, 123, RX_START + 0x1234, 1, 77, RX_START, RX_END - RX_START, 0))
        for changed in ((0, RX_START, RX_END, RX_START + 0x1234, 2, 123, 1, 77, RX_START, RX_END - RX_START, 0), (QUERY.RESULT_MAGIC, RX_START, RX_END, RX_END, 2, 123, 1, 77, RX_START, RX_END - RX_START, 0), (QUERY.RESULT_MAGIC, RX_START, RX_END, RX_START + 0x1234, 2, 0, 1, 77, RX_START, RX_END - RX_START, 0), (QUERY.RESULT_MAGIC, RX_START, RX_END, RX_START + 0x1234, 2, 123, 2, 77, RX_START, RX_END - RX_START, 0), (QUERY.RESULT_MAGIC, RX_START, RX_END, RX_START + 0x1234, 2, 123, 1, 77, RX_START + 0x4000, RX_END - RX_START, 0)):
            with self.assertRaises(ValueError): QUERY.decode_result(struct.pack(QUERY.RESULT_FORMAT, *changed), RX_START, RX_END)

    def test_query_entry_and_result_require_one_verified_map(self):
        QUERY.require_query_mapping(FakeClient(), PID, QUERY_ENTRY, QUERY_RESULT)
        with self.assertRaises(ValueError): QUERY.require_query_mapping(FakeClient(mapped=False), PID, QUERY_ENTRY, QUERY_RESULT)
        with self.assertRaises(ValueError): QUERY.require_query_mapping(FakeClient(), PID, QUERY_ENTRY, QUERY_ENTRY + 0x3FFF)
        with self.assertRaises(ValueError): QUERY.require_query_mapping(FakeClient(), PID, QUERY_ENTRY, QUERY_ENTRY - 1)

    def test_elf_rpc_packet_flow(self):
        entry = QUERY_ENTRY
        payload = b"\x7fELF" + bytes(100)
        fake = FakeSocket(struct.pack("<I", QUERY.SUCCESS) + struct.pack("<I", QUERY.SUCCESS) + struct.pack("<Q", entry))
        client = QUERY.DebugConnection.__new__(QUERY.DebugConnection)
        client.connection = fake
        self.assertEqual(client.load_and_run_rpc_elf(PID, payload), entry)
        self.assertEqual(fake.sent[0], struct.pack("<III", QUERY.MAGIC, QUERY.PROCESS_ELF_RPC, 8) + struct.pack("<II", PID, len(payload)))
        self.assertEqual(fake.sent[1], payload)

    def test_symbol_delta_uses_elf_entry(self):
        data = bytearray(64)
        data[:6] = b"\x7fELF\x02\x01"
        struct.pack_into("<HH", data, 16, 3, 62)
        struct.pack_into("<Q", data, 24, 0x10)
        with tempfile.TemporaryDirectory() as temporary:
            path = pathlib.Path(temporary) / "query.elf"
            path.write_bytes(data)
            with mock.patch.object(QUERY.subprocess, "run", return_value=types.SimpleNamespace(stdout="0000000000000540 D g_shellModuleQueryResult\n")):
                self.assertEqual(QUERY.query_symbol_delta(data, path), 0x530)


if __name__ == "__main__": unittest.main()
