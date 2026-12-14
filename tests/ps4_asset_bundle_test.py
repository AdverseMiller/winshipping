#!/usr/bin/env python3
"""Verify that PS4 icon bundles track the shared catalog as it changes."""

import hashlib
import io
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
PACKAGER = ROOT / "tools/package-ps4-assets.py"
STAGER = ROOT / "tools/stage-ps4-assets.sh"
ICON_BYTES = 40 * 40 * 4


def icon_name(name: str) -> str:
    return hashlib.sha256(name.encode("utf-8")).hexdigest()[:16] + ".rgba"


def write_catalog(source: Path, names: list[str]) -> list[str]:
    filenames = [icon_name(name) for name in names]
    source.mkdir()
    (source / "catalog.tsv").write_text("# normalized name\tfile\tdisplay name\n" + "".join(f"{name}\t{filename}\t{name}\n" for name, filename in zip(names, filenames)), encoding="utf-8")
    for filename in filenames: (source / filename).write_bytes(bytes([len(filename)]) * ICON_BYTES)
    return filenames


class Ps4AssetBundleTest(unittest.TestCase):
    def test_new_catalog_size_packages_and_stages(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "icons"
            bundle = root / "bundle.tar"
            names = write_catalog(source, ["test sword", "test shield"])
            package = subprocess.run([sys.executable, str(PACKAGER), "--source", str(source), "--output", str(bundle)], capture_output=True, text=True, check=False)
            self.assertEqual(package.returncode, 0, package.stderr)
            with tarfile.open(bundle) as archive:
                self.assertEqual(sorted(archive.getnames()), sorted(["item-icons/catalog.tsv", *("item-icons/" + name for name in names)]))
            stage = subprocess.run(["bash", str(STAGER), "--dry-run"], env={**os.environ, "PS4_ASSET_BUNDLE": str(bundle)}, capture_output=True, text=True, check=False)
            self.assertEqual(stage.returncode, 0, stage.stderr)
            self.assertIn("2 icons plus catalog", stage.stdout)
            self.assertEqual(stage.stdout.count("stage item-icons/"), 3)
            self.assertLess(stage.stdout.index("stage item-icons/" + names[0]), stage.stdout.index("stage item-icons/catalog.tsv"))

    def test_packager_rejects_missing_icon(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "icons"
            filenames = write_catalog(source, ["test sword"])
            (source / filenames[0]).unlink()
            package = subprocess.run([sys.executable, str(PACKAGER), "--source", str(source), "--output", str(root / "bundle.tar")], capture_output=True, text=True, check=False)
            self.assertNotEqual(package.returncode, 0)
            self.assertIn("missing or invalid", package.stderr)

    def test_stager_rejects_catalog_archive_mismatch(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            bundle = root / "bundle.tar"
            filename = icon_name("test sword")
            with tarfile.open(bundle, "w") as archive:
                for name, data in (("item-icons/catalog.tsv", f"test sword\t{filename}\tTest Sword\n".encode()), ("item-icons/" + filename, bytes(ICON_BYTES)), ("item-icons/" + icon_name("extra"), bytes(ICON_BYTES))):
                    entry = tarfile.TarInfo(name)
                    entry.size = len(data)
                    archive.addfile(entry, io.BytesIO(data))
            stage = subprocess.run(["bash", str(STAGER), "--dry-run"], env={**os.environ, "PS4_ASSET_BUNDLE": str(bundle)}, capture_output=True, text=True, check=False)
            self.assertNotEqual(stage.returncode, 0)
            self.assertIn("Catalog references do not match packaged icons", stage.stderr)


if __name__ == "__main__": unittest.main()
