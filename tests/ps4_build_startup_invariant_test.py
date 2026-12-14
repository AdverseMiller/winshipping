#!/usr/bin/env python3
"""Exercise the source guard that runs before either PS4 PRX is linked."""

import importlib.util
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
GUARD = ROOT / "src/platform/ps4/game/verify-inert-startup.py"
ENTRY = ROOT / "src/platform/ps4/game/Entry.cpp"
ENTRY_INERT = ROOT / "src/platform/ps4/game/EntryInert.cpp"
SPEC = importlib.util.spec_from_file_location("ps4_startup_guard", GUARD)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class StartupInvariantTest(unittest.TestCase):
    def test_current_entry_is_inert(self):
        self.assertEqual(MODULE.verify(ENTRY_INERT.read_text() + "\n" + ENTRY.read_text()), [])

    def test_observed_neo_policy_is_early_probe_only(self):
        source = ENTRY.read_text()
        self.assertIn("if (result == 0) result = activateStagedFrame(gpuMode, false);", source)
        self.assertIn("else result = activateStagedFrame(gpuMode, true);", source)
        self.assertIn("if (observedNeoDiagnostic) {", source)
        self.assertIn("request.descriptorPolicy = Winshipping::Ps4::Ingame::GnmDescriptorPolicy::ObservedNeoTarget;", source)

    def test_plugin_load_cannot_install_a_hook(self):
        changed = ENTRY_INERT.read_text().replace("int plugin_load(int argc, const char* argv[]) {\n    (void)argc;\n    (void)argv;\n    return 0;", "int plugin_load(int argc, const char* argv[]) {\n    (void)argc;\n    (void)argv;\n    installHook();\n    return 0;") + "\n" + ENTRY.read_text()
        self.assertIn("plugin_load", MODULE.verify(changed))

    def test_module_start_cannot_start_worker(self):
        changed = ENTRY_INERT.read_text() + "\n" + ENTRY.read_text().replace("int module_start(std::size_t argc, const void* argv) {\n    (void)argc;\n    (void)argv;\n    return 0;", "int module_start(std::size_t argc, const void* argv) {\n    (void)argc;\n    (void)argv;\n    startNativeRuntime();\n    return 0;")
        self.assertIn("module_start", MODULE.verify(changed))


if __name__ == "__main__":
    unittest.main()
