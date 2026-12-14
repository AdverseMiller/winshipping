#!/usr/bin/env python3
"""Keep the PS4 PRX load entry points free of work while opt-in code is linked."""

import re
import subprocess
import sys
from pathlib import Path


EXPECTED = {
    "plugin_load": "(void)argc;(void)argv;return0;",
    "module_start": "(void)argc;(void)argv;return0;",
}


def verify(source: str) -> list[str]:
    failures = []
    for name, expected in EXPECTED.items():
        matches = re.findall(rf"\bint\s+{name}\s*\([^{{;]*\)\s*\{{([^{{}}]*)\}}", source, re.DOTALL)
        if len(matches) != 1 or re.sub(r"\s+", "", matches[0]) != expected:
            failures.append(name)
    return failures


def verify_binary(elf: Path) -> list[str]:
    failures = []
    for name in EXPECTED:
        output = subprocess.run(["objdump", "-d", f"--disassemble={name}", str(elf)], check=True, capture_output=True, text=True).stdout
        match = re.search(rf"<{name}>:\n((?:[^\n]*\n)+?)(?:\n|$)", output)
        instructions = re.findall(r"^\s*[0-9a-f]+:\s+(?:[0-9a-f]{2}\s+)+([a-z][a-z0-9]*)\s*(.*?)\s*$", match.group(1), re.MULTILINE) if match else []
        allowed = {"push", "mov", "and", "xor", "pop", "ret", "nop", "nopl", "nopw", "endbr64"}
        if not instructions or any(mnemonic not in allowed for mnemonic, _ in instructions) or instructions[-1][0] != "ret" or not any(mnemonic == "xor" and operands == "%eax,%eax" for mnemonic, operands in instructions):
            failures.append(name)
    return failures


def main() -> int:
    if len(sys.argv) not in (3, 4):
        print("usage: verify-inert-startup.py EntryInert.cpp Entry.cpp [NativeSnapshotProbe.elf]", file=sys.stderr)
        return 2
    failures = verify(Path(sys.argv[1]).read_text() + "\n" + Path(sys.argv[2]).read_text())
    if len(sys.argv) == 4 and not failures:
        failures = verify_binary(Path(sys.argv[3]))
    if failures:
        print(f"PS4 startup is no longer inert: {', '.join(failures)}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
