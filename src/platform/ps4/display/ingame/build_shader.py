#!/usr/bin/env python3
"""Compile and validate the offline gfx700 RGBA overlay shader.

The object and generated header are host artifacts. This script does not submit
GPU work or install a PRX. Resource-word calculations follow VCFG (MIT).
"""

import argparse
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile


def section_bytes(data, offset, size):
    if offset < 0 or size < 0 or offset > len(data) or size > len(data) - offset:
        raise ValueError("ELF section outside object")
    return data[offset:offset + size]


def shader_words(data):
    section_bytes(data, 0, 64)
    if data[:7] != b"\x7fELF\x02\x01\x01":
        raise ValueError("expected little-endian ELF64")
    kind, machine, version = struct.unpack_from("<HHI", data, 16)
    flags = struct.unpack_from("<I", data, 48)[0]
    if (kind, machine, version) != (1, 224, 1) or flags & 0xff != 0x22:
        raise ValueError("expected relocatable gfx700 AMDGPU object")
    section_offset = struct.unpack_from("<Q", data, 40)[0]
    entry_size, count, names_index = struct.unpack_from("<HHH", data, 58)
    if entry_size != 64 or not 0 < names_index < count <= 4096:
        raise ValueError("invalid section table")
    section_bytes(data, section_offset, entry_size * count)
    sections = [struct.unpack_from("<IIQQQQIIQQ", data, section_offset + index * entry_size) for index in range(count)]
    names_section = sections[names_index]
    if names_section[1] != 3:
        raise ValueError("invalid section names")
    names = section_bytes(data, names_section[4], names_section[5])

    def name(offset):
        if offset >= len(names) or names.find(b"\0", offset) < 0:
            raise ValueError("invalid section name")
        return names[offset:names.index(b"\0", offset)].decode("ascii")

    text_indices = [index for index, section in enumerate(sections) if name(section[0]) == ".text"]
    if len(text_indices) != 1:
        raise ValueError("expected one .text section")
    text_index = text_indices[0]
    text = sections[text_index]
    if text[1] != 1 or text[2] & 6 != 6 or not text[5] or text[5] & 3:
        raise ValueError("invalid executable shader section")
    for index, section in enumerate(sections[1:], 1):
        if section[1] != 8:
            section_bytes(data, section[4], section[5])
        if section[1] in (4, 9) and section[5]:
            raise ValueError("shader contains relocations")
        if index != text_index and section[2] & 2 and section[5]:
            raise ValueError("shader requires another allocated section")

    main_found = False
    for section in sections:
        if section[1] != 2:
            continue
        if section[9] != 24 or section[5] % 24 or not 0 < section[6] < count or sections[section[6]][1] != 3:
            raise ValueError("invalid symbol table")
        strings = section_bytes(data, sections[section[6]][4], sections[section[6]][5])
        for offset in range(section[4], section[4] + section[5], 24):
            symbol_name, info, _, symbol_section, value, size = struct.unpack_from("<IBBHQQ", data, offset)
            if symbol_name >= len(strings) or strings.find(b"\0", symbol_name) < 0:
                raise ValueError("invalid symbol name")
            if strings[symbol_name:strings.index(b"\0", symbol_name)] == b"main":
                if main_found or info & 15 != 2 or symbol_section != text_index or value != 0 or not 0 < size <= text[5]:
                    raise ValueError("main must be a single function at .text offset zero")
                main_found = True
    if not main_found:
        raise ValueError("shader main function is missing")
    body = section_bytes(data, text[4], text[5])
    return list(struct.unpack("<%dI" % (len(body) // 4), body))


def resource_words(assembly):
    def stat(name):
        match = re.search(r";\s*" + name + r":\s*(\d+)", assembly)
        if not match:
            raise ValueError("missing " + name + " compiler statistic")
        return int(match.group(1))

    sgprs = stat("TotalNumSgprs")
    vgprs = stat("NumVgprs")
    scratch = stat("ScratchSize")
    lds = stat("LDSByteSize")
    if scratch or lds or not 1 <= sgprs <= 104 or not 1 <= vgprs <= 256:
        raise ValueError("shader exceeds scratch, LDS, or register limits")
    rsrc1 = (vgprs - 1) // 4 | (((sgprs + 7) // 8) << 6) | (0xc0 << 12) | (1 << 21)
    rsrc2 = (2 << 1) | (1 << 7) | (1 << 8)
    return rsrc1, rsrc2


def build(source, output, llc):
    body = source.read_text()
    if "; user_sgprs=2" not in body or "; tgid_y=1" not in body or "define amdgpu_cs void @main(ptr addrspace(4) inreg %tbl, i32 inreg %gx, i32 inreg %gy, i32 %tid)" not in body:
        raise ValueError("unexpected shader entry ABI")
    with tempfile.TemporaryDirectory(prefix="winshipping-osdrgba-") as temporary:
        object_path = Path(temporary) / "osdrgba.o"
        subprocess.run([llc, "-mcpu=gfx700", "-O2", "-filetype=obj", str(source), "-o", str(object_path)], check=True)
        assembly = subprocess.run([llc, "-mcpu=gfx700", "-O2", "-filetype=asm", str(source), "-o", "-"], check=True, capture_output=True, text=True).stdout
        if "buffer_load_dword" not in assembly or "image_load" not in assembly or "image_store" not in assembly:
            raise ValueError("RGBA shader is missing its expected buffer read or image load/store")
        words = shader_words(object_path.read_bytes())
        rsrc1, rsrc2 = resource_words(assembly)
    words += [0xbf810000] * (((len(words) + 16 + 63) & ~63) - len(words))
    lines = ["// Generated from osdrgba.ll; VCFG MIT notice is in VCFG-LICENSE.txt.", "#pragma once", "#include <stdint.h>", f"#define WINSHIPPING_OSDRGBA_RSRC1 0x{rsrc1:08x}u", f"#define WINSHIPPING_OSDRGBA_RSRC2 0x{rsrc2:08x}u", f"#define WINSHIPPING_OSDRGBA_WORDS {len(words)}u", f"static const uint32_t winshipping_osdrgba_code[{len(words)}] = {{"]
    lines.extend("    " + ", ".join(f"0x{word:08x}u" for word in words[index:index + 8]) + "," for index in range(0, len(words), 8))
    lines.extend(["};", ""])
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary_output = output.with_name(output.name + ".tmp")
    temporary_output.write_text("\n".join(lines))
    temporary_output.replace(output)
    return {"source_words": len(words), "rsrc1": rsrc1, "rsrc2": rsrc2}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path(__file__).with_name("osdrgba.ll"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--llc", default=shutil.which("llc"))
    args = parser.parse_args()
    if not args.llc:
        parser.error("llc with AMDGPU target is required")
    try:
        result = build(args.source, args.output, args.llc)
    except (ValueError, subprocess.CalledProcessError) as error:
        parser.error(str(error))
    print(f"gfx700 shader: {result['source_words']} padded words, RSRC1=0x{result['rsrc1']:08x}, RSRC2=0x{result['rsrc2']:08x}")


if __name__ == "__main__":
    main()
