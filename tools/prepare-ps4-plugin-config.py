#!/usr/bin/env python3
"""Prepare a title-specific GoldHEN plugins.ini candidate without console writes."""

import argparse
import hashlib
from pathlib import Path
import re


TITLE = "CUSA07022"
GAME_PLUGIN = "/data/GoldHEN/plugins/winshipping-game.prx"
SHELL_LOADER_PLUGIN = "/data/GoldHEN/plugins/winshipping-shell-loader.prx"
PLUGIN = GAME_PLUGIN
SECTION = re.compile(r"^\s*\[([^\]]+)\]\s*(?:[;#].*)?$")


def prepare(existing: bytes, plugin: str = PLUGIN) -> bytes:
    if plugin not in (GAME_PLUGIN, SHELL_LOADER_PLUGIN): raise ValueError("unknown winshipping plugin path")
    text = existing.decode("utf-8")
    if "\0" in text: raise ValueError("plugins.ini contains NUL bytes")
    newline = "\r\n" if "\r\n" in text else "\n"
    lines = text.splitlines(keepends=True)
    current = ""
    title_starts = []
    title_end = None
    already_present = False

    for index, line in enumerate(lines):
        stripped = line.strip()
        match = SECTION.fullmatch(stripped)
        if match:
            if current == TITLE: title_end = index
            current = match.group(1)
            if current == TITLE: title_starts.append(index)
            continue
        if not stripped or stripped[0] in ";#": continue
        entry = stripped.split("=", 1)[0].strip()
        if not entry.startswith("/data/GoldHEN/plugins/winshipping"): continue
        if current != TITLE: raise ValueError("a winshipping plugin is listed outside the target section")
        if entry != plugin: raise ValueError("a different winshipping plugin is already listed for the target")
        if stripped != plugin: raise ValueError("the target plugin entry has an explicit state or arguments")
        if already_present: raise ValueError("the target plugin entry is duplicated")
        already_present = True

    if len(title_starts) > 1: raise ValueError("multiple target sections are ambiguous")
    if already_present: return existing
    if not lines: return f"[{TITLE}]{newline}{plugin}{newline}".encode("utf-8")
    if title_starts:
        insert_at = title_end if title_end is not None else len(lines)
        if insert_at and not lines[insert_at - 1].endswith(("\n", "\r")): lines[insert_at - 1] += newline
        lines.insert(insert_at, plugin + newline)
        return "".join(lines).encode("utf-8")
    suffix = "" if text.endswith(("\n", "\r")) else newline
    return (text + suffix + newline + f"[{TITLE}]{newline}{plugin}{newline}").encode("utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path, help="saved copy of the existing console plugins.ini")
    parser.add_argument("--output", required=True, type=Path, help="new local candidate file; existing files are refused")
    parser.add_argument("--plugin", choices=("game", "shell-loader"), default="game", help="exact winshipping artifact to list")
    args = parser.parse_args()
    source = args.input.read_bytes()
    candidate = prepare(source, GAME_PLUGIN if args.plugin == "game" else SHELL_LOADER_PLUGIN)
    with args.output.open("xb") as output: output.write(candidate)
    before = hashlib.sha256(source).hexdigest()
    after = hashlib.sha256(candidate).hexdigest()
    print(f"Original SHA-256: {before}")
    print(f"Candidate SHA-256: {after}")
    print(f"Candidate saved: {args.output}")
    print("Offline preparation only; no PS4 file or setting was changed.")


if __name__ == "__main__": main()
