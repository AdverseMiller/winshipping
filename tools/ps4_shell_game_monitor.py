#!/usr/bin/env python3
"""Read ShellUI reader and frame timing counters without changing the console."""

import argparse
import pathlib
import struct
import subprocess
import tempfile
import time

from ps4_shellui_monitor import ReadOnlyPs4ctl, map_name_matches, parse_elf_segments, parse_info, parse_maps, parse_processes


GAME_MAGIC = 0x575347414D455231
MENU_MAGIC = 0x57534D454E553031
GAME_FORMAT = "<10Q2i"
MENU_FORMAT = "<8Q4i"


def exported_object(symbols, name, size):
    found = []
    for line in symbols.splitlines():
        parts = line.split()
        if len(parts) >= 8 and parts[3:6] == ["OBJECT", "GLOBAL", "DEFAULT"] and parts[-1] == name and parts[6] != "UND":
            found.append((int(parts[1], 16), int(parts[2])))
    if len(found) != 1 or found[0][1] != size: raise ValueError(f"missing or unexpected {name} export")
    return found[0][0]


def locate(maps, segments, module, offset, size):
    candidates = [entry for entry in maps if map_name_matches(entry[4], module) and entry[2] & 4 and entry[3] == 0]
    if len(candidates) != 1: raise ValueError("ShellUI menu executable map is missing or ambiguous")
    base = candidates[0][0]
    if not any(start <= offset and offset + size <= start + length and flags & 2 for start, length, flags in segments): raise ValueError("counter is outside writable ELF data")
    address = base + offset
    if len([entry for entry in maps if entry[0] <= address and address + size <= entry[1] and entry[2] & 1]) != 1: raise ValueError("counter has no unique readable process map")
    return base, address


def read_counter(client, pid, address, size, output):
    client.run("dump", str(pid), hex(address), str(size), str(output))
    data = output.read_bytes()
    output.unlink()
    if len(data) != size: raise ValueError("short counter read")
    return data


def sample(client, module, segments, game_offset, menu_offset, output):
    pid = parse_processes(client.run("ps"))
    parse_info(client.run("info", str(pid)), pid)
    maps = parse_maps(client.run("maps", str(pid)))
    base, game_address = locate(maps, segments, module, game_offset, struct.calcsize(GAME_FORMAT))
    menu_base, menu_address = locate(maps, segments, module, menu_offset, struct.calcsize(MENU_FORMAT))
    if menu_base != base: raise ValueError("counter exports are from different modules")
    game = struct.unpack(GAME_FORMAT, read_counter(client, pid, game_address, struct.calcsize(GAME_FORMAT), output))
    menu = struct.unpack(MENU_FORMAT, read_counter(client, pid, menu_address, struct.calcsize(MENU_FORMAT), output))
    if game[0] != GAME_MAGIC or menu[0] != MENU_MAGIC: raise ValueError("counter magic does not match this build")
    if parse_processes(client.run("ps")) != pid: raise ValueError("ShellUI PID changed during sample")
    return pid, base, game, menu


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", type=pathlib.Path, required=True)
    parser.add_argument("--module", required=True, help="exact versioned ShellUI PRX basename")
    parser.add_argument("--host", help="PS4 host override")
    parser.add_argument("--ps4ctl", default=str(pathlib.Path.home() / "programs/ps4-remote-workflow/ps4ctl"))
    parser.add_argument("--samples", type=int, default=6)
    parser.add_argument("--interval", type=float, default=2.0)
    args = parser.parse_args()
    if args.samples < 1 or args.samples > 60 or args.interval < 0.5 or args.interval > 30: parser.error("invalid samples or interval")
    symbols = subprocess.run(("readelf", "--dyn-syms", "-W", str(args.elf)), check=True, capture_output=True, text=True).stdout
    segments = parse_elf_segments(args.elf.read_bytes())
    game_offset = exported_object(symbols, "g_shellGameReadStats", struct.calcsize(GAME_FORMAT))
    menu_offset = exported_object(symbols, "g_shellMenuBridgeStats", struct.calcsize(MENU_FORMAT))
    client = ReadOnlyPs4ctl(args.ps4ctl, args.host)
    previous = None
    with tempfile.TemporaryDirectory(prefix="winshipping-shell-game-monitor-") as directory:
        output = pathlib.Path(directory) / "counter.bin"
        for index in range(args.samples):
            started = time.monotonic()
            pid, base, game, menu = sample(client, args.module, segments, game_offset, menu_offset, output)
            elapsed = time.monotonic() - started
            completed = game[1]
            rate = 0.0 if not previous else (completed - previous[0]) / max(started - previous[1], 0.001)
            previous = (completed, started)
            print(f"sample={index + 1} shell_pid={pid} prx_base={base:#x} game_pid={game[10]} state={game[11]} capture_hz={rate:.1f} captures={completed} capture_failures={game[2]} capture_last_us={game[3]} capture_peak_us={game[4]} read_calls={game[5]} read_bytes={game[6]} read_failures={game[7]} read96_median_ns={game[8]} read4096_median_ns={game[9]} frames_built={menu[1]} frames_applied={menu[2]} build_last_us={menu[3]} build_peak_us={menu[4]} upload_last_us={menu[5]} upload_peak_us={menu[6]} pad_samples={menu[7]} bridge_state={menu[8]} render_result={menu[9]} upload_result={menu[10]} pad_result={menu[11]} probe_s={elapsed:.2f}", flush=True)
            if index + 1 < args.samples: time.sleep(args.interval)


if __name__ == "__main__": main()
