#!/usr/bin/env python3
"""Load the Linux agent into an already-running Wine game process with a same-user debugger call."""

import argparse
import json
from pathlib import Path
import pwd
import re
import subprocess
import sys
import time


TARGET_NAMES = {"FortniteClient-Win64-Shipping.exe", "FortniteClient-Win64-Shipping_EAC_EOS.exe"}
PROJECT = Path(__file__).resolve().parent.parent
CLIENT = PROJECT / "build/winshipping-linux"
DEFAULT_LIBRARY = Path(f"/tmp/winshipping-agent-{PROJECT.stat().st_uid}/libwinshipping-agent.so")


def process_identity(pid):
    process = Path("/proc") / str(pid)
    arguments = [part.decode("utf-8", "replace") for part in (process / "cmdline").read_bytes().split(b"\0") if part]
    names = {argument.replace("\\", "/").rsplit("/", 1)[-1] for argument in arguments}
    target = next((name for name in TARGET_NAMES if name in names), None)
    stat = (process / "stat").read_text()
    start_time = stat[stat.rfind(")") + 2:].split()[19]
    return target, process.stat().st_uid, start_time


def agent_connected(pid):
    result = subprocess.run(["/bin/csu", str(CLIENT), "--agent-status", str(pid)], capture_output=True, text=True, timeout=5)
    return result.returncode == 0


def wait_for_gameplay_process(seconds):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        for process in Path("/proc").iterdir():
            if not process.name.isdecimal(): continue
            try:
                first = (process / "cmdline").read_bytes().split(b"\0", 1)[0].decode("utf-8", "replace")
            except OSError:
                continue
            if first.replace("\\", "/").rsplit("/", 1)[-1] == "FortniteClient-Win64-Shipping.exe": return int(process.name)
        time.sleep(0.5)
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid", type=int, nargs="?", help="running target Wine process ID")
    parser.add_argument("--wait", type=int, metavar="SECONDS", help="wait for the gameplay Shipping process, then load once")
    parser.add_argument("--library", type=Path, default=DEFAULT_LIBRARY, help="staged, game-readable Linux agent library")
    args = parser.parse_args()
    if args.wait is not None:
        if args.pid is not None or args.wait <= 0: parser.error("--wait requires positive seconds and no PID")
        print(f"Waiting up to {args.wait} seconds for FortniteClient-Win64-Shipping.exe", flush=True)
        args.pid = wait_for_gameplay_process(args.wait)
        if args.pid is None: print("Gameplay process did not appear before the deadline", file=sys.stderr); return 1
    if args.pid is None: parser.error("provide a PID or --wait SECONDS")
    if args.pid <= 0 or not args.library.is_file() or not CLIENT.is_file():
        parser.error("PID, staged library, and built Linux client are required")
    try:
        target, uid, start_time = process_identity(args.pid)
    except (OSError, IndexError, ValueError) as error:
        parser.error(f"cannot inspect target process: {error}")
    if not target: parser.error("PID does not name a supported target executable")
    if agent_connected(args.pid):
        print(f"Linux agent already connected in PID {args.pid} ({target})")
        return 0
    user = pwd.getpwuid(uid).pw_name
    library = json.dumps(str(args.library.resolve()))
    commands = ["/bin/csu", "/usr/bin/runuser", "-u", user, "--", "/usr/bin/gdb", "-q", "-nx", "-batch", "-p", str(args.pid), "-ex", "set pagination off", "-ex", "set confirm off", "-ex", f"set $ws = (void*)dlopen({library}, 2)", "-ex", 'printf "WS_HANDLE=%p\\n", $ws', "-ex", "detach"]
    try:
        result = subprocess.run(commands, capture_output=True, text=True, timeout=15)
    except subprocess.TimeoutExpired:
        print("Agent load timed out while attached to the game process", file=sys.stderr)
        return 1
    handle = re.search(r"WS_HANDLE=(0x[0-9a-fA-F]+)", result.stdout)
    if result.returncode or not handle or int(handle.group(1), 16) == 0:
        print(result.stdout + result.stderr, file=sys.stderr)
        return 1
    try:
        _, _, observed_start = process_identity(args.pid)
    except (OSError, IndexError, ValueError):
        print("Game process exited during agent load", file=sys.stderr)
        return 1
    if observed_start != start_time:
        print("PID changed during agent load", file=sys.stderr)
        return 1
    if not agent_connected(args.pid):
        print("Library mapped, but its agent socket did not answer", file=sys.stderr)
        return 1
    print(f"Linux agent connected in PID {args.pid} ({target}); handle {handle.group(1)}")
    return 0


if __name__ == "__main__": sys.exit(main())
