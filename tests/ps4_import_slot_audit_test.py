import importlib.util
from pathlib import Path
import struct
import unittest


SOURCE = Path(__file__).resolve().parents[1] / "src/platform/ps4/display/trace/import_slot_audit.py"
SPEC = importlib.util.spec_from_file_location("ps4_import_slot_audit", SOURCE)
AUDIT = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(AUDIT)


class ImportSlotAuditTest(unittest.TestCase):
    def test_read_only_slot_and_direct_call_candidate(self):
        text = bytearray(b"\x90" * 64)
        slots = bytearray(32)
        text_base = 0x1000
        slot_base = 0x2000
        stub = text_base + 0x10
        slot = slot_base + 8
        target = 0x5008
        text[0x10:0x20] = b"\xff\x25" + struct.pack("<i", slot - stub - 6) + b"\xcc" * 10
        text[0x20:0x25] = b"\xe8" + struct.pack("<i", stub - (text_base + 0x25))
        struct.pack_into("<Q", slots, 8, target)
        mappings = [{"start": text_base, "end": text_base + len(text), "protection": 5, "name": "executable"}, {"start": slot_base, "end": slot_base + len(slots), "protection": 1, "name": "executable"}, {"start": 0x5000, "end": 0x6000, "protection": 5, "name": "libSceVideoOut.sprx"}]
        thunks = AUDIT.scan_import_thunks(text, text_base, slots, slot_base, mappings, {"libSceVideoOut.sprx"})
        AUDIT.count_raw_calls(text, text_base, thunks)
        self.assertEqual(thunks[stub]["slot_va"], slot)
        self.assertEqual(thunks[stub]["target_va"], target)
        self.assertEqual(thunks[stub]["slot_protection"], 1)
        self.assertEqual(thunks[stub]["first_call_candidates"], [text_base + 0x20])

    def test_rejects_non_thunk_and_unaligned_slot(self):
        text = bytearray(b"\x90" * 48)
        slots = bytearray(32)
        text[0:16] = b"\xff\x25" + struct.pack("<i", 0x2001 - 0x1006) + b"\xcc" * 10
        text[16:32] = b"\xff\x25" + struct.pack("<i", 0x2008 - 0x1016) + b"\x90" * 10
        mappings = [{"start": 0x1000, "end": 0x1030, "protection": 5, "name": "executable"}, {"start": 0x2000, "end": 0x2020, "protection": 1, "name": "executable"}, {"start": 0x5000, "end": 0x6000, "protection": 5, "name": "libSceVideoOut.sprx"}]
        self.assertEqual(AUDIT.scan_import_thunks(text, 0x1000, slots, 0x2000, mappings, {"libSceVideoOut.sprx"}), {})


if __name__ == "__main__":
    unittest.main()
