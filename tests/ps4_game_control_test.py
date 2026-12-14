import struct
import sys
from pathlib import Path
import unittest
from unittest import mock


sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import ps4_game_control as control


class FakeClient:
    def __init__(self, processes, info):
        self._processes = processes
        self._info = info

    def processes(self):
        return self._processes

    def process_info(self, pid):
        return self._info[pid]


class GameControlTest(unittest.TestCase):
    def test_requires_exact_source_identity(self):
        client = FakeClient([(46, "ScePartyDaemon")], {46: (46, "ScePartyDaemon", "NPXS21002")})
        self.assertEqual(control.source_pid(client), 46)
        client._info[46] = (46, "ScePartyDaemon", "CUSA07022")
        with self.assertRaisesRegex(RuntimeError, "identity changed"): control.source_pid(client)

    def test_foreground_game_requires_matching_process_identity(self):
        client = FakeClient([(94, "eboot.bin")], {94: (94, "eboot.bin", "CUSA07022")})
        with mock.patch.object(control, "foreground", return_value={"pid": 94, "titleid": "CUSA07022", "version": "05.28"}):
            self.assertEqual(control.game_state(client)["pid"], 94)
            client._info[94] = (94, "eboot.bin", "CUSA99999")
            with self.assertRaisesRegex(RuntimeError, "identity changed"): control.game_state(client)

    def test_other_foreground_game_is_never_stopped(self):
        client = FakeClient([], {})
        with mock.patch.object(control, "foreground", return_value={"pid": 40, "titleid": "CUSA99999", "version": "01.00"}):
            with self.assertRaisesRegex(RuntimeError, "another game"): control.game_state(client)

    def test_result_rejects_wrong_action_and_pid(self):
        values = [control.RESULT_MAGIC, 1, 2, 3, 4, 3, 1, 46, 221, 100, 0x6000140C, 0, 0] + [1] * 8
        data = struct.pack(control.RESULT_FORMAT, *values)
        self.assertEqual(control.decode_result(data, "start", 46)["api_result"], 0x6000140C)
        with self.assertRaisesRegex(RuntimeError, "identity mismatch"): control.decode_result(data, "stop", 46)
        with self.assertRaisesRegex(RuntimeError, "identity mismatch"): control.decode_result(data, "start", 99)

    def test_start_accepts_verified_process_while_api_returns(self):
        values = [control.RESULT_MAGIC, 1, 2, 3, 4, 1, 1, 46, 221, 100, 0, 0, 0] + [1] * 8
        data = struct.pack(control.RESULT_FORMAT, *values)
        client = mock.Mock()
        client.load_and_run_rpc_elf.return_value = 0x4000
        client.read_memory.return_value = data
        observed = {"pid": 94, "titleid": "CUSA07022", "version": "05.28"}
        with mock.patch.object(control, "source_pid", return_value=46), mock.patch.object(control, "source_executable_map", return_value=(0x10000, 0x20000, 5)), mock.patch.object(control, "restore_source_protection"), mock.patch.object(control, "require_rpc_map"), mock.patch.object(control, "game_state", return_value=observed):
            result = control.execute(client, "start", 46, b"elf", 0x500)
        self.assertEqual(result["status"], 1)
        self.assertEqual(result["observed_game"], observed)

    def test_restores_only_expected_protection_change(self):
        client = mock.Mock()
        original = (0x10000, 0x20000, 5)
        with mock.patch.object(control, "source_executable_map", side_effect=[(0x10000, 0x20000, 7), original]):
            control.restore_source_protection(client, 46, original)
        client.request.assert_called_once_with(control.PROCESS_PROTECT, struct.pack("<IQII", 46, 0x10000, 0x10000, 5))
        client.status.assert_called_once()
        with mock.patch.object(control, "source_executable_map", return_value=(0x10000, 0x20000, 3)):
            with self.assertRaisesRegex(RuntimeError, "changed unexpectedly"): control.restore_source_protection(client, 46, original)


if __name__ == "__main__": unittest.main()
