#!/usr/bin/env python3
"""Inspect captured PS4 import thunks and slots without touching a console.

The input is a set of memory snapshots, not an ELF file. Call references are
byte-pattern candidates; disassemble a caller before assigning a symbol name.
"""

import argparse
import json
import mmap
from pathlib import Path
import struct


def mapping_for(address, mappings):
    for mapping in mappings:
        if mapping["start"] <= address < mapping["end"]:
            return mapping
    return None


def read_pointer(segment, base, address):
    offset = address - base
    if offset < 0 or offset + 8 > len(segment) or address & 7:
        return None
    return struct.unpack_from("<Q", segment, offset)[0]


def scan_import_thunks(text, text_base, slot_segment, slot_base, mappings, modules):
    """Return FF 25 RIP-relative thunks followed by ten INT3 pad bytes."""
    thunks = {}
    position = 0
    while True:
        position = text.find(b"\xff\x25", position)
        if position < 0:
            break
        if position + 16 <= len(text) and text[position + 6:position + 16] == b"\xcc" * 10:
            displacement = struct.unpack_from("<i", text, position + 2)[0]
            stub_va = text_base + position
            slot_va = stub_va + 6 + displacement
            target_va = read_pointer(slot_segment, slot_base, slot_va)
            slot_map = mapping_for(slot_va, mappings)
            target_map = mapping_for(target_va, mappings) if target_va is not None else None
            if slot_map and target_map and target_map["name"] in modules and target_map["protection"] & 4:
                thunks[stub_va] = {"stub_va": stub_va, "slot_va": slot_va, "target_va": target_va, "target_module": target_map["name"], "slot_protection": slot_map["protection"], "raw_call_candidates": 0, "first_call_candidates": []}
        position += 1
    return thunks


def count_raw_calls(text, text_base, thunks):
    """Count E8 rel32 byte patterns; instruction boundaries are not inferred."""
    position = 0
    while True:
        position = text.find(b"\xe8", position)
        if position < 0 or position + 5 > len(text):
            break
        target_va = text_base + position + 5 + struct.unpack_from("<i", text, position + 1)[0]
        thunk = thunks.get(target_va)
        if thunk:
            thunk["raw_call_candidates"] += 1
            if len(thunk["first_call_candidates"]) < 8:
                thunk["first_call_candidates"].append(text_base + position)
        position += 1


def audit(capture):
    mappings = json.loads((capture / "maps.json").read_text())
    executable = sorted((mapping for mapping in mappings if mapping["name"] == "executable" and mapping["end"] > mapping["start"]), key=lambda mapping: mapping["start"])
    if len(executable) < 2 or executable[0]["protection"] & 4 == 0 or executable[1]["protection"] & 1 == 0:
        raise ValueError("expected executable text and readable import-slot mappings")
    text_paths = list(capture.glob("*-text.bin"))
    slot_paths = list(capture.glob("*-rodata.bin"))
    if len(text_paths) != 1 or len(slot_paths) != 1:
        raise ValueError("expected exactly one text and one rodata capture")
    if text_paths[0].stat().st_size != executable[0]["end"] - executable[0]["start"] or slot_paths[0].stat().st_size != executable[1]["end"] - executable[1]["start"]:
        raise ValueError("capture lengths do not match mapped segments")
    modules = {"libSceVideoOut.sprx", "libSceGnmDriverForNeoMode.sprx", "libSceGnmDriver.sprx"}
    with text_paths[0].open("rb") as text_file, slot_paths[0].open("rb") as slot_file:
        with mmap.mmap(text_file.fileno(), 0, access=mmap.ACCESS_READ) as text, mmap.mmap(slot_file.fileno(), 0, access=mmap.ACCESS_READ) as slots:
            thunks = scan_import_thunks(text, executable[0]["start"], slots, executable[1]["start"], mappings, modules)
            count_raw_calls(text, executable[0]["start"], thunks)
    return {"capture": str(capture), "text_base": executable[0]["start"], "slot_base": executable[1]["start"], "thunks": sorted(thunks.values(), key=lambda thunk: thunk["stub_va"])}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, help="directory with maps.json and *-text/rodata.bin snapshots")
    args = parser.parse_args()
    print(json.dumps(audit(args.capture), indent=2))


if __name__ == "__main__":
    main()
