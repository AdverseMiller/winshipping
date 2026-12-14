#!/usr/bin/env python3
"""Check that the opt-in game PRX exposes the ShellUI loopback startup path."""

import pathlib
import subprocess
import sys


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: verify-shell-producer.py WinshippingShellProducer.elf", file=sys.stderr)
        return 2
    elf = pathlib.Path(sys.argv[1])
    symbols = subprocess.check_output(("readelf", "--dyn-syms", "-W", str(elf)), text=True)
    exported = {parts[7] for line in symbols.splitlines() if len(parts := line.split()) >= 8 and parts[4:6] == ["GLOBAL", "DEFAULT"]}
    required = {"plugin_load", "plugin_unload", "winshipping_ps4_shell_producer_status", "winshipping_runtime_configure_loopback"}
    missing = required - exported
    if missing:
        print(f"ShellUI producer is missing exports: {', '.join(sorted(missing))}", file=sys.stderr)
        return 1
    if "winshipping_ps4_production_startup_status" in exported:
        print("ShellUI producer unexpectedly links the GNM production startup", file=sys.stderr)
        return 1
    linked = subprocess.check_output(("nm", str(elf)), text=True)
    if not any(line.endswith(" T winshipping_runtime_start_shell") for line in linked.splitlines()):
        print("ShellUI producer is missing its internal runtime start", file=sys.stderr)
        return 1
    print("ShellUI producer startup exports: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
