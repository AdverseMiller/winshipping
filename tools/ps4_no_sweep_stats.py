#!/usr/bin/env python3
"""Read the active ShellUI no-sweep trial counters without changing the PS4."""

import argparse
import re
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path.home() / "programs/ps4-remote-workflow/src"))
from ps4ctl.debug import DebugClient


def symbol_offset(elf):
    output = subprocess.check_output(("readelf", "-Ws", str(elf)), text=True)
    matches = re.findall(r"(?m)^\s*\d+:\s+([0-9a-f]+)\s+104\s+OBJECT\s+GLOBAL\s+DEFAULT\s+\d+\s+g_shellCannonNoSweepStats$", output)
    if not matches or len(set(matches)) != 1: raise ValueError("no unique no-sweep stats symbol")
    return int(matches[0], 16)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--elf", type=Path, required=True)
    args = parser.parse_args()
    offset = symbol_offset(args.elf)
    with DebugClient(args.host, timeout=4) as client:
        shells = [(pid, name) for pid, name in client.processes() if name == "SceShellUI"]
        if len(shells) != 1: raise ValueError("expected one ShellUI process")
        pid = shells[0][0]
        mappings = [entry for entry in client.maps(pid) if Path(entry[4]).name.startswith("wsui-call-") and entry[2] == 0 and entry[3] & 4]
        if len(mappings) != 1: raise ValueError("expected one active ShellUI menu mapping")
        name = Path(mappings[0][4]).name
        data = client.read_memory(pid, mappings[0][0] + offset, 104)
        magic, steps, rejected, snapbacks, damage, queue_busy, requested_x, requested_y, observed_x, observed_y, start_health, health, vehicle, chest = struct.unpack("<QQQQQQddddffQQ", data)
        if magic != 0x57534E4F53574545: raise ValueError("no-sweep stats magic mismatch")
        print(f"pid={pid} menu={name} steps={steps} rejected={rejected} snapbacks={snapbacks} damage={damage} queue_busy={queue_busy} health={start_health:.1f}->{health:.1f} vehicle=0x{vehicle:x} chest=0x{chest:x} requested=({requested_x:.1f},{requested_y:.1f}) observed=({observed_x:.1f},{observed_y:.1f})")
        games = [(game_pid, game_name) for game_pid, game_name in client.processes() if game_name == "eboot.bin" and client.process_info(game_pid)["titleid"] == "CUSA07022"]
        if len(games) == 1 and vehicle:
            game_pid = games[0][0]
            root, = struct.unpack("<Q", client.read_memory(game_pid, vehicle + 0x1B0, 8))
            if 0x10000 <= root <= 0x7FFFFFFFFFFF and root & 7 == 0:
                position = struct.unpack("<ddd", client.read_memory(game_pid, root + 0x138, 24))
                print(f"current_vehicle_position=({position[0]:.1f},{position[1]:.1f},{position[2]:.1f}) delta_from_last_request={((position[0] - requested_x) ** 2 + (position[1] - requested_y) ** 2) ** 0.5:.1f} cm")


if __name__ == "__main__": main()
