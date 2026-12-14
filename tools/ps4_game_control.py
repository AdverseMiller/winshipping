#!/usr/bin/env python3
"""Start and close only CUSA07022 through a checked one-shot PS4 daemon RPC ELF."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import time

from ps4_shellui_module_query import DebugConnection, receive_exact


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "src/platform/ps4/game_control/build.sh"
DEFAULT_SDK = Path.home() / "programs/ps4-goldhen-rebuild/deps/ps4-payload-sdk/libPS4"
FOREGROUND_APP = 0xBDDD0006
FIRMWARE = 0xBD000500
PROCESS_PROTECT = 0xBDAA0008
TITLE_ID = "CUSA07022"
RESULT_MAGIC = 0x5753474354524C31
RESULT_FORMAT = "<5Q16i"
RESULT_SIZE = struct.calcsize(RESULT_FORMAT)
ACTION_NUMBERS = {"probe": 0, "start": 1, "stop": 2}
SUCCESS_STATUS = {"probe": 2, "start": 3, "stop": 4}


def foreground(client):
    client.request(FOREGROUND_APP)
    client.status()
    data = receive_exact(client.connection, 132)
    return {"pid": struct.unpack_from("<I", data)[0], "titleid": data[4:20].split(b"\0", 1)[0].decode("ascii", "replace"), "version": data[124:132].split(b"\0", 1)[0].decode("ascii", "replace")}


def firmware(client):
    client.request(FIRMWARE)
    value, = struct.unpack("<H", receive_exact(client.connection, 2))
    return value


def source_pid(client):
    matches = [pid for pid, name in client.processes() if name == "ScePartyDaemon"]
    if len(matches) != 1: raise RuntimeError(f"expected one ScePartyDaemon process, found {len(matches)}")
    pid = matches[0]
    if client.process_info(pid) != (pid, "ScePartyDaemon", "NPXS21002"): raise RuntimeError("ScePartyDaemon identity changed")
    return pid


def game_state(client):
    current = foreground(client)
    if current["pid"] and current["titleid"] == TITLE_ID:
        if client.process_info(current["pid"]) != (current["pid"], "eboot.bin", TITLE_ID): raise RuntimeError("foreground game process identity changed")
        return current
    if current["titleid"] and current["titleid"].startswith("CUSA"):
        raise RuntimeError(f"another game is foreground: {current['titleid']}")
    for pid, name in client.processes():
        if name != "eboot.bin": continue
        try: info = client.process_info(pid)
        except RuntimeError: continue
        if info[2] == TITLE_ID: raise RuntimeError(f"target pid {pid} is present but not foreground")
    return {"pid": 0, "titleid": "", "version": ""}


def build_elf(action, pid, sdk, output_dir):
    if not sdk.joinpath("linker.x").is_file(): raise FileNotFoundError(f"PS4 payload SDK linker script missing: {sdk / 'linker.x'}")
    environment = os.environ.copy()
    environment.update({"PS4_PAYLOAD_SDK": str(sdk), "WINSHIPPING_EXPECTED_SOURCE_PID": str(pid), "WINSHIPPING_GAME_CONTROL_ACTION": action, "PS4_GAME_CONTROL_OUTPUT_DIR": str(output_dir)})
    subprocess.run(("bash", str(BUILD)), cwd=ROOT, env=environment, check=True, capture_output=True, text=True, timeout=30)
    path = output_dir / "GameControl.elf"
    contents = path.read_bytes()
    if len(contents) < 64 or len(contents) > 65536 or contents[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<HH", contents, 16) != (3, 62): raise RuntimeError("built game-control image is not a small x86-64 PIE ELF")
    entry, = struct.unpack_from("<Q", contents, 24)
    symbols = subprocess.run(("nm", "-an", str(path)), check=True, capture_output=True, text=True, timeout=5).stdout
    matches = [line.split() for line in symbols.splitlines() if re.search(r"\bg_gameControlResult$", line)]
    if len(matches) != 1 or len(matches[0]) != 3 or matches[0][1] != "D": raise RuntimeError("missing initialized game-control result symbol")
    delta = int(matches[0][0], 16) - entry
    if delta < 0 or delta > 65536: raise RuntimeError("game-control result is outside the small RPC image")
    return contents, delta, hashlib.sha256(contents).hexdigest()


def require_rpc_map(client, pid, entry, address):
    matches = []
    for raw, _ in client.maps(pid):
        start, end, offset, protection = raw
        if start <= entry < end and start <= address and address + RESULT_SIZE <= end and offset == 0 and protection & 7 == 7: matches.append((start, end))
    if len(matches) != 1: raise RuntimeError("RPC entry and result are not in one readable writable executable mapping")


def source_executable_map(client, pid):
    matches = []
    for raw, name in client.maps(pid):
        start, end, offset, protection = raw
        if name == "executable" and offset == 0 and protection & 4: matches.append((start, end, protection))
    if len(matches) != 1: raise RuntimeError("source executable mapping is absent or ambiguous")
    return matches[0]


def restore_source_protection(client, pid, original):
    current = source_executable_map(client, pid)
    if current == original: return
    start, end, protection = original
    if current != (start, end, 7) or protection != 5 or end - start > 0xFFFFFFFF: raise RuntimeError(f"source executable mapping changed unexpectedly: before={original}, after={current}")
    client.request(PROCESS_PROTECT, struct.pack("<IQII", pid, start, end - start, protection))
    client.status()
    if source_executable_map(client, pid) != original: raise RuntimeError("could not restore original source executable protection")


def decode_result(data, action, pid):
    if len(data) != RESULT_SIZE: raise RuntimeError("short game-control result")
    magic, launch, user_address, app_address, kill_address, status, actual_action, actual_pid, count, user_id, api_result, app_id, reserved, *resolution = struct.unpack(RESULT_FORMAT, data)
    if magic != RESULT_MAGIC or actual_action != ACTION_NUMBERS[action] or actual_pid != pid or reserved != 0: raise RuntimeError("game-control result identity mismatch")
    if count < 0 or count >= 512: raise RuntimeError("invalid module count in game-control result")
    return {"status": status, "module_count": count, "launch_address": launch, "foreground_user_address": user_address, "get_app_id_address": app_address, "kill_address": kill_address, "user_id": user_id, "api_result": api_result, "app_id": app_id, "module_matches": resolution[:4], "symbol_matches": resolution[4:]}


def execute(client, action, pid, contents, delta):
    if source_pid(client) != pid: raise RuntimeError("ScePartyDaemon changed before action")
    original_map = source_executable_map(client, pid)
    try:
        entry = client.load_and_run_rpc_elf(pid, contents)
        address = entry + delta
        require_rpc_map(client, pid, entry, address)
        deadline = time.monotonic() + (75 if action == "start" else 15)
        observed_game = None
        while True:
            result = decode_result(client.read_memory(pid, address, RESULT_SIZE), action, pid)
            if result["status"] not in (0, 1): break
            if action == "start":
                observed_game = game_state(client)
                if observed_game["pid"]: break
            if time.monotonic() >= deadline: break
            time.sleep(0.25)
        require_rpc_map(client, pid, entry, address)
        if source_pid(client) != pid: raise RuntimeError("ScePartyDaemon changed during action")
        result["entry"] = entry
        result["result_address"] = address
        if observed_game and observed_game["pid"]: result["observed_game"] = observed_game
        return result
    finally:
        try: same_source = source_pid(client) == pid
        except (OSError, ConnectionError, RuntimeError): same_source = False
        if same_source: restore_source_protection(client, pid, original_map)


def wait_for_game(client, running, timeout):
    deadline = time.monotonic() + timeout
    while True:
        state = game_state(client)
        if bool(state["pid"]) == running: return state
        if time.monotonic() >= deadline: raise RuntimeError(f"target did not become {'running' if running else 'stopped'} within {timeout:.0f} seconds; last state={state}")
        time.sleep(0.5)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("status", "probe", "start", "stop", "restart"))
    parser.add_argument("--host", default="192.168.40.119")
    parser.add_argument("--payload-sdk", type=Path, default=DEFAULT_SDK)
    parser.add_argument("--execute", action="store_true", help="send the action ELF to the console; otherwise only build it")
    args = parser.parse_args()
    client = DebugConnection(args.host)
    try:
        pid = source_pid(client)
        initial = game_state(client)
        current_firmware = firmware(client)
        if args.action == "status":
            print(json.dumps({"source_pid": pid, "firmware": current_firmware, "game": initial}, sort_keys=True))
            return
        if current_firmware != 1402: raise RuntimeError(f"game control is pinned to firmware 14.02, found {current_firmware}")
        actions = ("stop", "start") if args.action == "restart" else (args.action,)
        if args.action == "start" and initial["pid"]:
            print(json.dumps({"already_running": initial}, sort_keys=True))
            return
        if args.action == "stop" and not initial["pid"]:
            print(json.dumps({"already_stopped": True}, sort_keys=True))
            return
        if args.action == "restart" and not initial["pid"]: raise RuntimeError("restart requires a running target process")
        for action in actions:
            output_dir = ROOT / "build/ps4-game-control" / f"party-{pid}-{action}"
            contents, delta, digest = build_elf(action, pid, args.payload_sdk, output_dir)
            if not args.execute:
                print(json.dumps({"action": action, "source_pid": pid, "elf": str(output_dir / 'GameControl.elf'), "sha256": digest, "size": len(contents), "result_delta": delta}, sort_keys=True))
                continue
            result = execute(client, action, pid, contents, delta)
            print(json.dumps({"action": action, "source_pid": pid, "elf_sha256": digest, "result": result}, sort_keys=True), flush=True)
            if result["status"] != SUCCESS_STATUS[action] and not (action == "start" and result["status"] == 1 and result.get("observed_game")): raise RuntimeError(f"{action} was rejected with status {result['status']} and API result {result['api_result']:#x}")
            if action == "start":
                state = wait_for_game(client, True, 45)
                print(json.dumps({"started": state}, sort_keys=True), flush=True)
            elif action == "stop":
                state = wait_for_game(client, False, 20)
                print(json.dumps({"stopped": state}, sort_keys=True), flush=True)
    finally:
        client.close()


if __name__ == "__main__":
    try: main()
    except (OSError, ConnectionError, ValueError, RuntimeError, subprocess.SubprocessError) as error: raise SystemExit(f"PS4 game control stopped: {error}")
