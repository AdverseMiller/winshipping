#!/usr/bin/env python3
"""Check that the opt-in title-start PRX starts a worker and keeps module_start inert."""

import re
import subprocess
import sys
from pathlib import Path


def disassembly(elf: Path, symbol: str) -> str:
    return subprocess.run(["objdump", "-d", f"--disassemble={symbol}", str(elf)], check=True, capture_output=True, text=True).stdout


def verify(elf: Path) -> list[str]:
    failures = []
    plugin = disassembly(elf, "plugin_load")
    symbols = subprocess.run(["nm", "-an", str(elf)], check=True, capture_output=True, text=True).stdout
    worker_symbols = re.findall(r"\b[tT]\s+(\S*startupThreadMain\S*)", symbols)
    worker = disassembly(elf, worker_symbols[0]) if len(worker_symbols) == 1 else ""
    if not re.search(r"<plugin_load>:\n", plugin) or "scePthreadCreate" not in plugin or "<winshipping_early_pixel_activate_once>" in plugin:
        failures.append("plugin_load does not start only the bounded worker")
    if len(worker_symbols) != 1 or len(re.findall(r"\bcall\s+[^\n]*<winshipping_early_pixel_activate_once>", worker)) != 1 or "waitForEarlyImports" not in worker:
        failures.append("startup worker does not gate one activation on import readiness")
    first_return = plugin.split("\tret", 1)[0]
    if not re.search(r"\bxor\s+%eax,%eax", first_return) or "\tret" not in plugin:
        failures.append("plugin_load does not return zero")
    module = disassembly(elf, "module_start")
    if not re.search(r"<module_start>:\n", module) or re.search(r"\bcall\b", module) or not re.search(r"\bxor\s+%eax,%eax", module) or "\tret" not in module:
        failures.append("module_start is not inert")
    return failures


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: verify-early-startup.py EarlyPixelDiagnostic.elf", file=sys.stderr)
        return 2
    failures = verify(Path(sys.argv[1]))
    if failures:
        print("PS4 early startup check failed: " + "; ".join(failures), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
