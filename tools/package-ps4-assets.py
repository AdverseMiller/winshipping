#!/usr/bin/env python3
"""Package the shared loot icon catalog for the PS4 data directory."""

import argparse
import io
from pathlib import Path
import re
import tarfile


ICON_BYTES = 40 * 40 * 4
ICON_NAME = re.compile(r"[0-9a-f]{16}\.rgba\Z")


def catalog_files(source: Path) -> list[Path]:
    catalog = source / "catalog.tsv"
    if not catalog.is_file(): raise ValueError(f"missing catalog: {catalog}")
    icons = set()
    for number, line in enumerate(catalog.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("#"): continue
        fields = line.split("\t")
        if len(fields) < 3 or not fields[0]: raise ValueError(f"invalid catalog row {number}")
        name = fields[1]
        if not ICON_NAME.fullmatch(name): raise ValueError(f"unsafe icon filename on row {number}: {name}")
        icon = source / name
        if icon.is_symlink() or not icon.is_file() or icon.stat().st_size != ICON_BYTES: raise ValueError(f"missing or invalid 40x40 RGBA icon on row {number}: {icon}")
        icons.add(icon)
    if not icons: raise ValueError("catalog has no icons")
    return [catalog, *sorted(icons)]


def package(source: Path, output: Path) -> int:
    files = catalog_files(source)
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = output.with_suffix(output.suffix + ".tmp")
    with tarfile.open(temporary, "w") as archive:
        for path in files:
            data = path.read_bytes()
            entry = tarfile.TarInfo(f"item-icons/{path.name}")
            entry.size = len(data)
            entry.mode = 0o644
            entry.mtime = 0
            entry.uid = 0
            entry.gid = 0
            archive.addfile(entry, io.BytesIO(data))
    temporary.replace(output)
    return len(files) - 1


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path("assets/item-icons"))
    parser.add_argument("--output", type=Path, default=Path("build/ps4/winshipping-assets.tar"))
    arguments = parser.parse_args()
    count = package(arguments.source, arguments.output)
    print(f"PS4 icon bundle: {arguments.output} ({count} icons)")


if __name__ == "__main__": main()
