import importlib.util
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock


SCRIPT = Path(__file__).resolve().parents[1] / "tools/deploy-ps4-pair.py"
SPEC = importlib.util.spec_from_file_location("deploy_ps4_pair", SCRIPT)
DEPLOY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(DEPLOY)
AGENT = "/data/GoldHEN/plugins/winshipping-headless-agent-123456789abc.prx"


class PluginConfigTest(unittest.TestCase):
    def test_replaces_only_target_agent(self):
        original = b"[CUSA07022]\r\n/data/GoldHEN/plugins/winshipping-headless-agent-aaaaaaaaaaaa.prx\r\n[CUSA00001]\r\n/data/GoldHEN/plugins/example.prx\r\n"
        expected = b"[CUSA07022]\r\n" + AGENT.encode() + b"\r\n[CUSA00001]\r\n/data/GoldHEN/plugins/example.prx\r\n"
        self.assertEqual(DEPLOY.replace_agent_entry(original, AGENT), expected)

    def test_rejects_winshipping_entry_in_other_title(self):
        original = b"[CUSA07022]\n[CUSA00001]\n/data/GoldHEN/plugins/winshipping-headless-agent-aaaaaaaaaaaa.prx\n"
        with self.assertRaises(ValueError): DEPLOY.replace_agent_entry(original, AGENT)

    def test_rejects_duplicate_agent(self):
        original = b"[CUSA07022]\n/data/GoldHEN/plugins/winshipping-headless-agent-aaaaaaaaaaaa.prx\n/data/GoldHEN/plugins/winshipping-headless-agent-bbbbbbbbbbbb.prx\n"
        with self.assertRaises(ValueError): DEPLOY.replace_agent_entry(original, AGENT)

    def test_archive_retains_exact_prx_and_elf(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            menu = root / "source.prx"
            elf = root / "source.elf"
            menu.write_bytes(b"prx bytes")
            elf.write_bytes(b"elf bytes")
            DEPLOY.archive_menu(root / "archive", menu, elf, "wsui-call-12345678.prx")
            record = json.loads((root / "archive/active-menu.json").read_text())
            self.assertEqual((root / "archive" / record["prx"]).read_bytes(), menu.read_bytes())
            self.assertEqual((root / "archive" / record["elf"]).read_bytes(), elf.read_bytes())
            self.assertEqual(record["sha256"], hashlib.sha256(menu.read_bytes()).hexdigest())

    def test_corrupt_remote_menu_uses_fresh_name(self):
        with tempfile.TemporaryDirectory() as directory:
            menu = Path(directory) / "menu.prx"
            menu.write_bytes(b"menu bytes")
            initial = "wsui-call-123456789abcdef0.prx"
            with mock.patch.object(DEPLOY, "stage_binary", side_effect=[RuntimeError("remote path already contains different bytes"), None]) as stage:
                with mock.patch.object(DEPLOY.secrets, "token_hex", return_value="aabbccdd"):
                    chosen = DEPLOY.stage_menu_binary("ps4ctl", "ps4", menu, initial, "/mnt/sandbox/NPXS20001_001/Temp")
            expected = f"wsui-call-{hashlib.sha256(menu.read_bytes()).hexdigest()[:8]}aabbccdd.prx"
            self.assertEqual(chosen, expected)
            self.assertEqual(stage.call_count, 2)
            self.assertTrue(stage.call_args.args[3].endswith(expected))

    def test_corrupt_remote_agent_uses_fresh_name(self):
        with tempfile.TemporaryDirectory() as directory:
            agent = Path(directory) / "agent.prx"
            agent.write_bytes(b"agent bytes")
            initial = "winshipping-headless-agent-123456789abcdef0.prx"
            with mock.patch.object(DEPLOY, "stage_binary", side_effect=[RuntimeError("remote path already contains different bytes"), None]) as stage:
                with mock.patch.object(DEPLOY.secrets, "token_hex", return_value="aabbccdd"):
                    chosen = DEPLOY.stage_agent_binary("ps4ctl", "ps4", agent, initial)
            expected = f"winshipping-headless-agent-{hashlib.sha256(agent.read_bytes()).hexdigest()[:8]}aabbccdd.prx"
            self.assertEqual(chosen, expected)
            self.assertEqual(stage.call_count, 2)
            self.assertTrue(stage.call_args.args[3].endswith(expected))

    def test_selects_newest_shell_sandbox_without_active_menu(self):
        with mock.patch.object(DEPLOY.ftplib, "FTP") as connection:
            ftp = connection.return_value.__enter__.return_value
            ftp.nlst.return_value = ["NPXS20001_000", "NPXS20001_001", "CUSA07022_000"]
            self.assertEqual(DEPLOY.menu_remote_path("ps4", None), "/mnt/sandbox/NPXS20001_001/Temp")

    def test_selects_sandbox_containing_active_menu(self):
        with mock.patch.object(DEPLOY.ftplib, "FTP") as connection:
            ftp = connection.return_value.__enter__.return_value
            ftp.nlst.side_effect = lambda path: ["NPXS20001_000", "NPXS20001_001"] if path == "/mnt/sandbox" else ["wsui-call-12345678.prx"] if path.endswith("_000/Temp") else []
            self.assertEqual(DEPLOY.menu_remote_path("ps4", ("wsui-call-12345678.prx", 1, 2)), "/mnt/sandbox/NPXS20001_000/Temp")

    def test_skips_stale_sandbox_without_temp(self):
        def listing(path):
            if path == "/mnt/sandbox": return ["NPXS20001_000", "NPXS20001_001"]
            if path.endswith("_000/Temp"): raise DEPLOY.ftplib.error_perm("550 File unavailable")
            return ["wsui-call-12345678.prx"]
        with mock.patch.object(DEPLOY.ftplib, "FTP") as connection:
            connection.return_value.__enter__.return_value.nlst.side_effect = listing
            self.assertEqual(DEPLOY.menu_remote_path("ps4", ("wsui-call-12345678.prx", 1, 2)), "/mnt/sandbox/NPXS20001_001/Temp")

    def test_cleanup_requires_advancing_shellui_callbacks(self):
        active = "state=installed callbacks=100 main=100 bitmap=0\nstate=installed callbacks=130 main=130 bitmap=0\n"
        stalled = "state=installed callbacks=100 main=100 bitmap=0\nstate=installed callbacks=100 main=100 bitmap=0\n"
        with mock.patch.object(DEPLOY, "run", return_value=active): DEPLOY.require_active_ui_callbacks("ps4ctl", "ps4", "menu.elf", "menu.prx")
        with mock.patch.object(DEPLOY, "run", return_value=stalled):
            with self.assertRaisesRegex(RuntimeError, "not advancing"): DEPLOY.require_active_ui_callbacks("ps4ctl", "ps4", "menu.elf", "menu.prx")

if __name__ == "__main__": unittest.main()
