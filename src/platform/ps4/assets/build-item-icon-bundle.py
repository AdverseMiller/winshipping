#!/usr/bin/env python3
"""Build the deterministic, deduplicated item icon data embedded in the game PRX."""

import argparse
from pathlib import Path
import re
import struct


ICON_BYTES = 40 * 40 * 4
ICON_NAME = re.compile(r"[0-9a-f]{16}\.rgba\Z")
MAGIC = b"WSICONS1"


def normalize(name: str) -> str:
    words = []
    word = []
    for character in name:
        if character.isascii() and character.isalnum(): word.append(character.lower())
        elif word:
            words.append("".join(word))
            word.clear()
    if word: words.append("".join(word))
    return " ".join(words)


def catalog_entries(source: Path) -> dict[str, str]:
    catalog = source / "catalog.tsv"
    if not catalog.is_file(): raise ValueError(f"missing catalog: {catalog}")
    entries = {}
    for number, line in enumerate(catalog.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith("#"): continue
        fields = line.split("\t")
        if len(fields) < 3: raise ValueError(f"invalid catalog row {number}")
        name = normalize(fields[0])
        filename = fields[1]
        if not name or not ICON_NAME.fullmatch(filename): raise ValueError(f"invalid name or icon filename on row {number}")
        if name in entries and entries[name] != filename: raise ValueError(f"conflicting icon aliases on row {number}: {name}")
        entries[name] = filename
    if not entries: raise ValueError("catalog has no icons")
    return entries


def build_bundle(source: Path) -> bytes:
    entries = catalog_entries(source)
    filenames = sorted(set(entries.values()))
    if len(entries) > 10000 or len(filenames) > 10000: raise ValueError("catalog exceeds embedded bundle limits")
    indices = {filename: index for index, filename in enumerate(filenames)}
    output = bytearray(struct.pack("<8sII", MAGIC, len(entries), len(filenames)))
    for name in sorted(entries):
        encoded = name.encode("ascii")
        if len(encoded) > 65535: raise ValueError(f"catalog name is too long: {name}")
        output.extend(struct.pack("<HH", len(encoded), indices[entries[name]]))
        output.extend(encoded)
    for filename in filenames:
        path = source / filename
        if path.is_symlink() or not path.is_file(): raise ValueError(f"missing or invalid icon: {path}")
        icon = path.read_bytes()
        if len(icon) != ICON_BYTES: raise ValueError(f"invalid 40x40 RGBA icon: {path}")
        output.extend(icon)
    return bytes(output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path("assets/item-icons"))
    parser.add_argument("--output", type=Path, required=True)
    arguments = parser.parse_args()
    bundle = build_bundle(arguments.source)
    arguments.output.parent.mkdir(parents=True, exist_ok=True)
    temporary = arguments.output.with_suffix(arguments.output.suffix + ".tmp")
    temporary.write_bytes(bundle)
    temporary.replace(arguments.output)
    print(f"PS4 embedded item icon bundle: {arguments.output} ({len(bundle)} bytes)")


if __name__ == "__main__": main()
