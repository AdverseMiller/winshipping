import importlib.util
from pathlib import Path
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "tools/prepare-ps4-plugin-config.py"
SPEC = importlib.util.spec_from_file_location("ps4_plugin_config", SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class PluginConfigTest(unittest.TestCase):
    def test_preserves_existing_sections_and_adds_title_entry(self):
        existing = b"; user config\n[default]\n/data/GoldHEN/plugins/game_patch.prx\n\n[CUSA07022]\n/data/GoldHEN/plugins/other.prx\n[CUSA12345]\n/data/GoldHEN/plugins/afr.prx\n"
        expected = existing.replace(b"[CUSA12345]", b"/data/GoldHEN/plugins/winshipping-game.prx\n[CUSA12345]")
        result = MODULE.prepare(existing)
        self.assertEqual(result, expected)
        self.assertEqual(MODULE.prepare(result), result)

    def test_new_section_preserves_crlf_and_final_line(self):
        existing = b"[default]\r\n/data/GoldHEN/plugins/game_patch.prx"
        self.assertEqual(MODULE.prepare(existing), existing + b"\r\n\r\n[CUSA07022]\r\n/data/GoldHEN/plugins/winshipping-game.prx\r\n")

    def test_ambiguous_or_other_winshipping_entries_fail(self):
        cases = [
            b"[CUSA07022]\n[CUSA07022]\n",
            b"[default]\n/data/GoldHEN/plugins/winshipping-game.prx\n",
            b"[CUSA07022]\n/data/GoldHEN/plugins/winshipping-videoout-resolve.prx\n",
            b"[CUSA07022]\n/data/GoldHEN/plugins/winshipping-game.prx=false\n",
            b"[CUSA07022]\n/data/GoldHEN/plugins/winshipping-game.prx\n/data/GoldHEN/plugins/winshipping-game.prx\n",
            b"[CUSA07022]\n\0\n",
        ]
        for existing in cases:
            with self.subTest(existing=existing), self.assertRaises(ValueError): MODULE.prepare(existing)

    def test_shell_loader_candidate_from_absent_config(self):
        result = MODULE.prepare(b"", MODULE.SHELL_LOADER_PLUGIN)
        self.assertEqual(result, b"[CUSA07022]\n/data/GoldHEN/plugins/winshipping-shell-loader.prx\n")
        self.assertEqual(MODULE.prepare(result, MODULE.SHELL_LOADER_PLUGIN), result)
        with self.assertRaises(ValueError): MODULE.prepare(result, MODULE.GAME_PLUGIN)

    def test_shell_loader_rejects_other_winshipping_entries(self):
        existing = b"[CUSA07022]\n/data/GoldHEN/plugins/winshipping-game.prx\n"
        with self.assertRaises(ValueError): MODULE.prepare(existing, MODULE.SHELL_LOADER_PLUGIN)


if __name__ == "__main__": unittest.main()
