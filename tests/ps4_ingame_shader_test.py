import importlib.util
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


SOURCE = Path(__file__).resolve().parents[1] / "src/platform/ps4/display/ingame/build_shader.py"
SPEC = importlib.util.spec_from_file_location("ps4_ingame_shader", SOURCE)
SHADER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SHADER)


class IngameShaderTest(unittest.TestCase):
    def test_gfx700_shader_has_validated_resource_contract(self):
        llc = shutil.which("llc")
        if not llc:
            self.skipTest("llc is unavailable on this host")
        with tempfile.TemporaryDirectory(prefix="winshipping-shader-test-") as temporary:
            output = Path(temporary) / "osdrgba_code.h"
            result = SHADER.build(SOURCE.with_name("osdrgba.ll"), output, llc)
            contents = output.read_text()
            self.assertGreaterEqual(result["source_words"], 64)
            self.assertEqual(result["source_words"] % 64, 0)
            self.assertIn(f'WINSHIPPING_OSDRGBA_WORDS {result["source_words"]}u', contents)
            self.assertIn(f'WINSHIPPING_OSDRGBA_RSRC1 0x{result["rsrc1"]:08x}u', contents)
            self.assertIn(f'WINSHIPPING_OSDRGBA_RSRC2 0x{result["rsrc2"]:08x}u', contents)
            self.assertIn("VCFG MIT notice", contents)
            shader_source = SOURCE.with_name("osdrgba.ll").read_text()
            self.assertIn("raw.buffer.load.i32", shader_source)
            self.assertIn("%a8 = lshr i32 %rgba, 24", shader_source)
            self.assertIn("%rd = fsub float %b, %dr", shader_source)
            self.assertIn("%bd = fsub float %r, %db", shader_source)
            self.assertNotIn("palette", shader_source.lower())
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-x", "c", "-fsyntax-only", "-"], input=f'#include "{output}"\n_Static_assert(WINSHIPPING_OSDRGBA_WORDS >= 64u, "shader words");\nint main(void) {{ return winshipping_osdrgba_code[0] == 0; }}\n', text=True, check=True)
            root = SOURCE.parents[5]
            binary = Path(temporary) / "shader-bundle-test"
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(root / "src"), "-I", str(output.parent), str(root / "tests/ps4_shader_bundle_test.cpp"), str(SOURCE.with_name("ShaderBundle.cpp")), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
