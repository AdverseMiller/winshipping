#!/usr/bin/env python3

import importlib.util
import pathlib
import struct
import tempfile
import unittest


SOURCE = pathlib.Path(__file__).resolve().parents[1] / "tools/ps4_shellui_monitor.py"
SPEC = importlib.util.spec_from_file_location("ps4_shellui_monitor", SOURCE)
MONITOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MONITOR)

MODULE = "winshipping-shellui-static-test.prx"
BASE = 0x800000000
MAPS = f"{BASE:016x}-{BASE + 0x6000:016x} prot=5 offset=0 /Temp/{MODULE}\n{BASE + 0x10000:016x}-{BASE + 0x15000:016x} prot=3 offset=10000 anon:module-data\n"
PROCESSES = "    42  SceShellUI\n    73  eboot.bin\n"
INFO = "pid: 42\nname: SceShellUI\npath: /system/vsh/SceShellUI\ntitleid: NPXS20001\n"
SYMBOL = "    91: 0000000000014050   112 OBJECT  GLOBAL DEFAULT   17 g_shellUpdateHookStats\n"
WORKER_SYMBOL = "    92: 00000000000140c0     4 OBJECT  GLOBAL DEFAULT   17 g_shellUpdateWorkerResult\n"
PROTECTION_SYMBOL = "    93: 00000000000140d0    88 OBJECT  GLOBAL DEFAULT   17 g_shellUpdateProtectionTrace\n"
MAX_PROTECTION_SYMBOL = "    94: 0000000000014140    64 OBJECT  GLOBAL DEFAULT   17 g_shellUpdateMaxProtectionTrace\n"


def fake_elf():
    output = bytearray(64 + 56 * 2)
    output[:16] = b"\x7fELF\x02\x01\x01" + bytes(9)
    struct.pack_into("<HHIQQQIHHHHHH", output, 16, 3, 62, 1, 0, 64, 0, 0, 64, 56, 2, 0, 0, 0)
    struct.pack_into("<IIQQQQQQ", output, 64, 1, 5, 0, 0, 0, 0, 0x6000, 0x4000)
    struct.pack_into("<IIQQQQQQ", output, 120, 1, 6, 0, 0x10000, 0, 0, 0x5000, 0x4000)
    return bytes(output)


def fake_stats(**changes):
    fields = [MONITOR.MAGIC, 0x81A92E180, 0x9A000F160, 137, 136, 0, 134, 2910, 0x1234, 2, 0, -9999, -9999, 0, 1, 1, 0, 1, 0]
    names = ["magic", "entry", "original_target", "callbacks", "main_callbacks", "receiver_callbacks", "last_us", "max_us", "ui_thread", "state", "bitmap_result", "receiver_result", "receiver_start_result", "active_callbacks", "first_image_attempted", "main_thread_proof", "hide_requested", "ever_hooked", "ui_callback_depth"]
    for name, value in changes.items(): fields[names.index(name)] = value
    return struct.pack(MONITOR.STATS_FORMAT, *fields)


def fake_protection_trace():
    return struct.pack(MONITOR.PROTECTION_FORMAT, MONITOR.PROTECTION_MAGIC, 0x81A92E180, 0x81A92C000, 0x81A92C000, 0x81A930000, 0x81A92C000, 0x81A930000, 0, 5, 0, 0, 5, 0, -5, 0)


def fake_max_protection_trace():
    return struct.pack(MONITOR.MAX_PROTECTION_FORMAT, MONITOR.MAX_PROTECTION_MAGIC, 0x81A92E180, 0x81A92C000, 0x9A000F160, 5, 0, 0, 7, 0, 0, 5, 0)


class FakeClient:
    def __init__(self, data=None, worker_result=-23):
        self.calls = []
        self.data = data or fake_stats()
        self.worker_result = worker_result

    def run(self, *arguments):
        self.calls.append(arguments)
        if arguments[0] == "ps": return PROCESSES
        if arguments[0] == "info": return INFO
        if arguments[0] == "maps": return MAPS
        if arguments[0] == "dump":
            length = int(arguments[3])
            pathlib.Path(arguments[4]).write_bytes(struct.pack("<i", self.worker_result) if length == 4 else fake_protection_trace() if length == MONITOR.PROTECTION_SIZE else fake_max_protection_trace() if length == MONITOR.MAX_PROTECTION_SIZE else self.data)
            return "saved bytes"
        raise AssertionError(f"unexpected operation: {arguments[0]}")


class ShellUiMonitorTest(unittest.TestCase):
    def test_elf_symbol_maps_and_stats_fixture(self):
        segments = MONITOR.parse_elf_segments(fake_elf())
        symbol = MONITOR.parse_symbol(SYMBOL)
        self.assertEqual(symbol, 0x14050)
        self.assertEqual(MONITOR.parse_processes(PROCESSES), 42)
        MONITOR.parse_info(INFO, 42)
        self.assertEqual(MONITOR.locate_stats(MONITOR.parse_maps(MAPS), MODULE, symbol, segments), (BASE, BASE + symbol))
        self.assertEqual(MONITOR.decode_stats(fake_stats())["bitmap_result"], 0)

    def test_ps4debug_32_byte_map_name_truncation(self):
        truncated = f"/Temp/{MODULE}"[:32]
        self.assertEqual(len(truncated), 32)
        maps = MAPS.replace(f"/Temp/{MODULE}", truncated)
        self.assertEqual(MONITOR.locate_stats(MONITOR.parse_maps(maps), MODULE, 0x14050, MONITOR.parse_elf_segments(fake_elf())), (BASE, BASE + 0x14050))
        self.assertFalse(MONITOR.map_name_matches("/Temp/winshipping-shellui-other", MODULE))

    def test_short_hash_first_module_name(self):
        module = "wsui-5ec08e7d.prx"
        maps = MAPS.replace(MODULE, module)
        self.assertEqual(MONITOR.locate_stats(MONITOR.parse_maps(maps), module, 0x14050, MONITOR.parse_elf_segments(fake_elf())), (BASE, BASE + 0x14050))

    def test_ps4debug_zero_extent_sentinel(self):
        sentinel = "0000000000000000-0000000000000000 prot=0 offset=0 \n"
        self.assertEqual(MONITOR.parse_maps(sentinel + MAPS), MONITOR.parse_maps(MAPS))

    def test_optional_worker_result_symbol_and_sample(self):
        self.assertIsNone(MONITOR.parse_worker_symbol(SYMBOL))
        self.assertEqual(MONITOR.parse_worker_symbol(WORKER_SYMBOL), 0x140c0)
        client = FakeClient(worker_result=-23)
        with tempfile.TemporaryDirectory() as temporary:
            output = pathlib.Path(temporary) / "stats.bin"
            _, _, stats = MONITOR.sample(client, MODULE, 0x14050, MONITOR.parse_elf_segments(fake_elf()), output, 0x140c0)
            self.assertFalse(output.exists())
        self.assertEqual(stats["worker_result"], -23)
        self.assertEqual([call[0] for call in client.calls], ["ps", "info", "maps", "dump", "dump", "ps", "info", "maps"])
        with self.assertRaises(ValueError): MONITOR.parse_worker_symbol(WORKER_SYMBOL + WORKER_SYMBOL)
        with self.assertRaises(ValueError): MONITOR.parse_worker_symbol(WORKER_SYMBOL.replace("     4 OBJECT", "     8 OBJECT"))

    def test_optional_protection_trace_symbol_and_sample(self):
        self.assertIsNone(MONITOR.parse_protection_symbol(SYMBOL))
        self.assertEqual(MONITOR.parse_protection_symbol(PROTECTION_SYMBOL), 0x140d0)
        client = FakeClient()
        with tempfile.TemporaryDirectory() as temporary:
            output = pathlib.Path(temporary) / "stats.bin"
            _, _, stats = MONITOR.sample(client, MODULE, 0x14050, MONITOR.parse_elf_segments(fake_elf()), output, None, 0x140d0)
            self.assertFalse(output.exists())
        self.assertEqual(stats["protection_trace"]["result"], -5)
        self.assertEqual(stats["protection_trace"]["after_protection"], 5)
        self.assertEqual([call[0] for call in client.calls], ["ps", "info", "maps", "dump", "dump", "ps", "info", "maps"])
        with self.assertRaises(ValueError): MONITOR.parse_protection_symbol(PROTECTION_SYMBOL + PROTECTION_SYMBOL)
        with self.assertRaises(ValueError): MONITOR.decode_protection_trace(fake_protection_trace()[:8])
        with self.assertRaises(ValueError): MONITOR.decode_protection_trace(bytes(MONITOR.PROTECTION_SIZE))

    def test_optional_max_protection_trace_symbol_and_sample(self):
        self.assertIsNone(MONITOR.parse_max_protection_symbol(SYMBOL))
        self.assertEqual(MONITOR.parse_max_protection_symbol(MAX_PROTECTION_SYMBOL), 0x14140)
        client = FakeClient()
        with tempfile.TemporaryDirectory() as temporary:
            output = pathlib.Path(temporary) / "stats.bin"
            _, _, stats = MONITOR.sample(client, MODULE, 0x14050, MONITOR.parse_elf_segments(fake_elf()), output, None, None, 0x14140)
            self.assertFalse(output.exists())
        self.assertEqual(stats["max_protection_trace"]["raised_protection"], 7)
        self.assertEqual(stats["max_protection_trace"]["restored_protection"], 5)
        self.assertEqual([call[0] for call in client.calls], ["ps", "info", "maps", "dump", "dump", "ps", "info", "maps"])
        with self.assertRaises(ValueError): MONITOR.parse_max_protection_symbol(MAX_PROTECTION_SYMBOL + MAX_PROTECTION_SYMBOL)
        with self.assertRaises(ValueError): MONITOR.decode_max_protection_trace(fake_max_protection_trace()[:8])
        with self.assertRaises(ValueError): MONITOR.decode_max_protection_trace(bytes(MONITOR.MAX_PROTECTION_SIZE))

    def test_sample_uses_read_only_commands_and_rechecks_mapping(self):
        client = FakeClient()
        with tempfile.TemporaryDirectory() as temporary:
            output = pathlib.Path(temporary) / "stats.bin"
            pid, base, stats = MONITOR.sample(client, MODULE, 0x14050, MONITOR.parse_elf_segments(fake_elf()), output)
            self.assertFalse(output.exists())
        self.assertEqual((pid, base, stats["state"], stats["callbacks"]), (42, BASE, "installed", 137))
        self.assertEqual([call[0] for call in client.calls], ["ps", "info", "maps", "dump", "ps", "info", "maps"])

    def test_rejects_ambiguous_or_mismatched_inputs(self):
        segments = MONITOR.parse_elf_segments(fake_elf())
        with self.assertRaises(ValueError): MONITOR.parse_processes(PROCESSES + "    74  SceShellUI\n")
        with self.assertRaises(ValueError): MONITOR.parse_info(INFO.replace("NPXS20001", "CUSA07022"), 42)
        with self.assertRaises(ValueError): MONITOR.locate_stats(MONITOR.parse_maps(MAPS + MAPS.splitlines()[0] + "\n"), MODULE, 0x14050, segments)
        with self.assertRaises(ValueError): MONITOR.locate_stats(MONITOR.parse_maps(MAPS), "other.prx", 0x14050, segments)
        with self.assertRaises(ValueError): MONITOR.parse_symbol(SYMBOL + SYMBOL)
        with self.assertRaises(ValueError): MONITOR.decode_stats(fake_stats(magic=0))
        with self.assertRaises(ValueError): MONITOR.decode_stats(fake_stats(state=99))

    def test_rejects_truncated_or_wrong_elf(self):
        with self.assertRaises(ValueError): MONITOR.parse_elf_segments(b"not an ELF")
        with self.assertRaises(ValueError): MONITOR.parse_elf_segments(fake_elf()[:80])

    def test_command_allowlist_rejects_mutations_before_subprocess(self):
        client = MONITOR.ReadOnlyPs4ctl("/missing/ps4ctl")
        for operation in ("send-bin", "inject-elf", "kill-app", "reboot-hard", "stage"):
            with self.assertRaises(ValueError): client.run(operation)


if __name__ == "__main__": unittest.main()
