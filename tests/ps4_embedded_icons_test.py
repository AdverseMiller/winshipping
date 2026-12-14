#!/usr/bin/env python3
"""Check deterministic embedding and equivalence with the file-backed icon catalog."""

from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
GENERATOR = ROOT / "src/platform/ps4/assets/build-item-icon-bundle.py"
ASSETS = ROOT / "assets/item-icons"


def main() -> None:
    with tempfile.TemporaryDirectory() as directory:
        output = Path(directory)
        first = output / "first" / "item-icons.bundle"
        second = output / "second" / "item-icons.bundle"
        for bundle in (first, second): subprocess.run(["python3", str(GENERATOR), "--source", str(ASSETS), "--output", str(bundle)], check=True)
        if first.read_bytes() != second.read_bytes(): raise AssertionError("embedded bundle is not deterministic")
        binary = output / "item-icons.bundle"
        binary.write_bytes(first.read_bytes())
        icon_object = output / "item-icons-bundle.o"
        subprocess.run(["objcopy", "-I", "binary", "-O", "elf64-x86-64", "-B", "i386:x86-64", "--rename-section", ".data=.rodata,alloc,load,readonly,data,contents", "item-icons.bundle", "item-icons-bundle.o"], cwd=output, check=True)
        exe = output / "embedded-icons-test"
        sources = [ROOT / "tests/ps4_embedded_icons_test.cpp", ROOT / "src/platform/ps4/assets/EmbeddedItemIcons.cpp", ROOT / "src/ui/ItemIconCatalog.cpp", ROOT / "src/ui/ItemOverlay.cpp", ROOT / "src/ui/UiDrawList.cpp", ROOT / "src/ui/BitmapFont.cpp", ROOT / "src/overlay/Color.cpp", ROOT / "src/items/AmmoPickup.cpp"]
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wl,-z,noexecstack", "-I" + str(ROOT / "src"), *(str(source) for source in sources), str(icon_object), "-o", str(exe)], check=True)
        subprocess.run([str(exe), str(ASSETS), str(binary)], check=True)
    print("PS4 embedded icon bundle tests passed")


if __name__ == "__main__": main()
