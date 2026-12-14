#!/usr/bin/env python3
"""Build and deploy the paired PS4 game agent and ShellUI menu in one command."""

import argparse
import ftplib
import hashlib
import io
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
TITLE = "CUSA07022"
AGENT_REMOTE = "/data/GoldHEN/plugins"
MENU_SANDBOX = re.compile(r"^NPXS20001_([0-9]{3})$")
CONFIG_REMOTE = "/data/GoldHEN/plugins.ini"
MAP = re.compile(r"^([0-9a-f]{16})-([0-9a-f]{16}) prot=([0-9a-f]+) offset=([0-9a-f]+) (.*)$")
SECTION = re.compile(r"^\s*\[([^\]]+)\]\s*(?:[;#].*)?$")
MENU_NAME = re.compile(r"^wsui(?:-menu|-fly|-call)?-[0-9a-f]{8,16}\.prx$")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(*args, env=None, timeout=45):
    result = subprocess.run(args, cwd=ROOT, env=env, text=True, capture_output=True, timeout=timeout)
    if result.returncode: raise RuntimeError(f"{' '.join(map(str, args))}: {result.stderr.strip() or result.stdout.strip()}")
    return result.stdout.strip()


def ps4(ps4ctl, host, *args):
    return run(str(ps4ctl), "--host", host, *map(str, args), timeout=60)


def shell_pid(ps4ctl, host, require_closed):
    processes = [(int(pid), name) for pid, name in re.findall(r"(?m)^\s*(\d+)\s+(\S+)\s*$", ps4(ps4ctl, host, "ps"))]
    shells = [pid for pid, name in processes if name == "SceShellUI"]
    if len(shells) != 1: raise RuntimeError("expected exactly one SceShellUI process")
    shell = shells[0]
    info = ps4(ps4ctl, host, "info", shell)
    if f"pid: {shell}" not in info or "titleid: NPXS20001" not in info: raise RuntimeError("ShellUI identity changed")
    if require_closed:
        for pid, name in processes:
            if name == "eboot.bin" and f"titleid: {TITLE}" in ps4(ps4ctl, host, "info", pid): raise RuntimeError("close the target before replacing the game agent")
    return shell


def menu_mapping(ps4ctl, host, pid):
    candidates = []
    for line in ps4(ps4ctl, host, "maps", pid).splitlines():
        match = MAP.fullmatch(line)
        if not match: continue
        start, end, protection, offset, name = match.groups()
        if MENU_NAME.fullmatch(name) and int(offset, 16) == 0 and int(protection, 16) & 4: candidates.append((name, int(start, 16), int(end, 16)))
    if len(candidates) > 1: raise RuntimeError("multiple ShellUI menus are mapped")
    return candidates[0] if candidates else None


def replace_agent_entry(contents, remote):
    text = contents.decode("utf-8")
    if "\0" in text: raise ValueError("plugins.ini contains NUL bytes")
    newline = "\r\n" if "\r\n" in text else "\n"
    lines = text.splitlines(keepends=True)
    section = None
    found = []
    insert_at = None
    for index, line in enumerate(lines):
        match = SECTION.fullmatch(line.strip())
        if match:
            if section == TITLE: insert_at = index
            section = match.group(1)
            continue
        entry = line.strip()
        if entry.startswith("/data/GoldHEN/plugins/winshipping"):
            if section != TITLE or not re.fullmatch(r"/data/GoldHEN/plugins/winshipping-headless-agent-[0-9a-f]{8,16}\.prx", entry): raise ValueError("unexpected Winshipping plugin entry")
            found.append(index)
    if len(found) > 1: raise ValueError("duplicate Winshipping agent entries")
    if found:
        lines[found[0]] = remote + ("\r\n" if lines[found[0]].endswith("\r\n") else "\n")
    elif section == TITLE or insert_at is not None:
        index = len(lines) if section == TITLE else insert_at
        lines.insert(index, remote + newline)
    else:
        if lines and not lines[-1].endswith(("\r", "\n")): lines[-1] += newline
        lines.extend((newline, f"[{TITLE}]{newline}", remote + newline))
    return "".join(lines).encode("utf-8")


def read_remote(host, path):
    chunks = []
    with ftplib.FTP(timeout=10) as ftp:
        ftp.connect(host, 2121)
        ftp.login()
        ftp.retrbinary(f"RETR {path}", chunks.append)
    return b"".join(chunks)


def write_remote(host, path, contents):
    with ftplib.FTP(timeout=10) as ftp:
        ftp.connect(host, 2121)
        ftp.login()
        ftp.storbinary(f"STOR {path}", io.BytesIO(contents))
    if read_remote(host, path) != contents: raise RuntimeError(f"remote readback differs from uploaded bytes: {path}")


def read_config(host): return read_remote(host, CONFIG_REMOTE)
def write_config(host, contents): write_remote(host, CONFIG_REMOTE, contents)


def stage_binary(ps4ctl, host, local, remote):
    ps4(ps4ctl, host, "stage", local, "--remote", remote)


def menu_remote_path(host, current):
    with ftplib.FTP(timeout=10) as ftp:
        ftp.connect(host, 2121)
        ftp.login()
        roots = sorted((Path(entry).name for entry in ftp.nlst("/mnt/sandbox") if MENU_SANDBOX.fullmatch(Path(entry).name)))
        if not roots: raise RuntimeError("no ShellUI sandbox is mounted")
        mounted = []
        for root in roots:
            try: entries = {Path(entry).name for entry in ftp.nlst(f"/mnt/sandbox/{root}/Temp")}
            except ftplib.error_perm: continue
            mounted.append((root, entries))
        if not mounted: raise RuntimeError("no ShellUI Temp directory is mounted")
        if current:
            matches = [root for root, entries in mounted if current[0] in entries]
            if len(matches) != 1: raise RuntimeError(f"mapped ShellUI menu does not identify one sandbox: {matches}")
            return f"/mnt/sandbox/{matches[0]}/Temp"
        return f"/mnt/sandbox/{mounted[-1][0]}/Temp"


def stage_menu_binary(ps4ctl, host, menu, name, remote_dir):
    for attempt in range(4):
        try:
            stage_binary(ps4ctl, host, menu, f"{remote_dir}/{name}")
            return name
        except RuntimeError as error:
            if "remote path already contains different bytes" not in str(error) or attempt == 3: raise
            name = f"wsui-call-{digest(menu)[:8]}{secrets.token_hex(4)}.prx"
    raise RuntimeError("could not choose an unused ShellUI menu name")


def stage_agent_binary(ps4ctl, host, agent, name):
    for attempt in range(4):
        try:
            stage_binary(ps4ctl, host, agent, f"{AGENT_REMOTE}/{name}")
            return name
        except RuntimeError as error:
            if "remote path already contains different bytes" not in str(error) or attempt == 3: raise
            name = f"winshipping-headless-agent-{digest(agent)[:8]}{secrets.token_hex(4)}.prx"
    raise RuntimeError("could not choose an unused game agent name")


def wait_mapping(ps4ctl, host, pid, expected, present):
    deadline = time.monotonic() + 15
    while True:
        current = menu_mapping(ps4ctl, host, pid)
        if present and current and current[0] == expected: return current
        if not present and current is None: return None
        if time.monotonic() >= deadline: raise RuntimeError(f"ShellUI mapping did not become {'present' if present else 'absent'}: {current}")
        time.sleep(0.5)


def monitor(ps4ctl, host, elf, name, state):
    output = run("python3", str(ROOT / "tools/ps4_shellui_monitor.py"), "--elf", str(elf), "--module", name, "--ps4ctl", str(ps4ctl), "--host", host, "--samples", "1", timeout=40)
    if f"state={state}" not in output: raise RuntimeError(f"ShellUI menu state is not {state}: {output}")


def require_active_ui_callbacks(ps4ctl, host, elf, name):
    output = run("python3", str(ROOT / "tools/ps4_shellui_monitor.py"), "--elf", str(elf), "--module", name, "--ps4ctl", str(ps4ctl), "--host", host, "--samples", "2", "--interval", "0.5", timeout=45)
    samples = [re.search(r"\bstate=(\w+).*\bcallbacks=(\d+).*\bmain=(\d+).*\bbitmap=(-?\d+)", line) for line in output.splitlines()]
    if len(samples) != 2 or any(sample is None for sample in samples) or any(sample.group(1) != "installed" or sample.group(4) != "0" for sample in samples) or int(samples[1].group(2)) <= int(samples[0].group(2)) or int(samples[1].group(3)) <= int(samples[0].group(3)):
        raise RuntimeError(f"ShellUI UI callback is not advancing; cleanup would wait for a frame that cannot hide the old bitmap: {output}")


def wait_installed(ps4ctl, host, elf, name):
    for attempt in range(4):
        try: monitor(ps4ctl, host, elf, name, "installed"); return
        except RuntimeError as error:
            if "state=fault" in str(error) or attempt == 3: raise
            time.sleep(1)


def build_query(sdk, work, pid, mapping):
    _, start, end = mapping
    env = os.environ.copy()
    env.update(PS4_PAYLOAD_SDK=str(sdk), WINSHIPPING_EXPECTED_SHELL_PID=str(pid), WINSHIPPING_EXPECTED_MODULE_RX_START=hex(start), WINSHIPPING_EXPECTED_MODULE_RX_END=hex(end), PS4_SHELL_QUERY_OUTPUT_DIR=str(work / "query"))
    run(str(ROOT / "src/platform/ps4/display/shell/load/query/build.sh"), env=env)
    return work / "query/ShellModuleQuery.elf"


def query_handle(host, pid, mapping, elf):
    name, start, end = mapping
    output = run("python3", str(ROOT / "tools/ps4_shellui_module_query.py"), "--host", host, "--pid", str(pid), "--module", name, "--rx-start", hex(start), "--rx-end", hex(end), "--elf", str(elf), "--sha256", digest(elf), timeout=30)
    match = re.search(r"\bmodule_handle=(\d+)\b", output)
    if not match: raise RuntimeError(f"module query returned no handle: {output}")
    return int(match.group(1))


def send_loader(ps4ctl, host, sdk, work, action, value):
    env = os.environ.copy()
    env.update(PS4_PAYLOAD_SDK=str(sdk), PS4_SHELL_LOAD_OUTPUT_DIR=str(work / action))
    if action == "load": env["WINSHIPPING_SHELL_PRX_NAME"] = value
    else: env["WINSHIPPING_EXPECTED_MODULE_HANDLE"] = str(value)
    script = "build.sh" if action == "load" else "build-unload.sh"
    artifact = "ShellLoadPayloader.elf" if action == "load" else "ShellUnloadPayloader.elf"
    run(str(ROOT / "src/platform/ps4/display/shell/load" / script), env=env)
    ps4(ps4ctl, host, "send-bin", work / action / artifact)


def archive_menu(state_dir, menu, elf, name):
    state_dir.mkdir(parents=True, exist_ok=True)
    target_elf = state_dir / f"{name}.elf"
    target_prx = state_dir / name
    shutil.copy2(elf, target_elf)
    shutil.copy2(menu, target_prx)
    record = {"name": name, "sha256": digest(target_prx), "elf": target_elf.name, "prx": target_prx.name}
    temporary = state_dir / "active-menu.json.tmp"
    temporary.write_text(json.dumps(record, indent=2) + "\n")
    temporary.replace(state_dir / "active-menu.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.1.26")
    parser.add_argument("--ps4ctl", type=Path, default=Path.home() / "programs/ps4-remote-workflow/ps4ctl")
    parser.add_argument("--sdk", type=Path, default=Path.home() / "programs/ps4-goldhen-rebuild/deps/ps4-payload-sdk/libPS4")
    parser.add_argument("--agent", type=Path, default=ROOT / "build/ps4-headless-agent/WinshippingHeadlessAgent.prx")
    parser.add_argument("--menu", type=Path, default=ROOT / "build/ps4-shell-menu/WinshippingShellMenu.prx")
    parser.add_argument("--menu-elf", type=Path, default=ROOT / "build/ps4-shell-menu/WinshippingShellMenu.elf")
    parser.add_argument("--state-dir", type=Path, default=ROOT / "build/ps4-deploy-state")
    parser.add_argument("--no-build", action="store_true", help="use existing build artifacts")
    parser.add_argument("--menu-only", action="store_true", help="replace only ShellUI menu while the target keeps running")
    parser.add_argument("--record-current", action="store_true", help="record an already loaded matching menu for future safe swaps")
    args = parser.parse_args()
    pid = shell_pid(args.ps4ctl, args.host, not args.record_current and not args.menu_only)
    print(f"ShellUI pid={pid}; game {'may be running' if args.record_current or args.menu_only else 'closed'}", flush=True)
    if not args.no_build and not args.record_current:
        env = os.environ.copy()
        env.setdefault("OO_PS4_TOOLCHAIN", "/tmp/openorbis-v0.5.4")
        env.setdefault("GOLDHEN_SDK", str(Path.home() / "programs/ps4-goldhen-rebuild/deps/GoldHEN_Plugins_SDK"))
        if not args.menu_only: run("make", "ps4-headless-agent", env=env, timeout=120)
        run("make", "ps4-shell-menu", env=env, timeout=120)
    for artifact in (args.menu, args.menu_elf) if args.menu_only else (args.agent, args.menu, args.menu_elf):
        if not artifact.is_file(): raise RuntimeError(f"missing build artifact: {artifact}")
    agent_name = f"winshipping-headless-agent-{digest(args.agent)[:16]}.prx" if not args.menu_only else None
    menu_name = f"wsui-call-{digest(args.menu)[:16]}.prx"
    current = menu_mapping(args.ps4ctl, args.host, pid)
    menu_remote = menu_remote_path(args.host, current)
    if args.record_current:
        if not current or current[0] != menu_name: raise RuntimeError(f"active ShellUI menu does not match the supplied PRX: {current}")
        wait_installed(args.ps4ctl, args.host, args.menu_elf, menu_name)
        archive_menu(args.state_dir, args.menu, args.menu_elf, menu_name)
        print(f"Recorded active menu {menu_name}; no console changes")
        return
    if current and current[0] != menu_name:
        record_path = args.state_dir / "active-menu.json"
        if not record_path.is_file(): raise RuntimeError("old menu ELF is not archived; refusing to unload an unverified callback")
        record = json.loads(record_path.read_text())
        if record.get("name") != current[0] or not (args.state_dir / record.get("elf", "")).is_file(): raise RuntimeError("archived menu does not match the mapped old menu")
        old_elf = args.state_dir / record["elf"]
    else:
        old_elf = None
    with tempfile.TemporaryDirectory(prefix="winshipping-ps4-deploy-") as directory:
        work = Path(directory)
        original = read_config(args.host) if not args.menu_only else None
        candidate = None
        if original is not None:
            (work / "plugins.ini.before").write_bytes(original)
            agent_name = stage_agent_binary(args.ps4ctl, args.host, args.agent, agent_name)
            candidate = replace_agent_entry(original, f"{AGENT_REMOTE}/{agent_name}")
            (work / "plugins.ini.candidate").write_bytes(candidate)
            print(f"Staged agent {agent_name}", flush=True)
        if not current or current[0] != menu_name: menu_name = stage_menu_binary(args.ps4ctl, args.host, args.menu, menu_name, menu_remote)
        print(f"Staged menu {menu_name}", flush=True)
        try:
            if old_elf:
                require_active_ui_callbacks(args.ps4ctl, args.host, old_elf, current[0])
                query = build_query(args.sdk, work, pid, current)
                handle = query_handle(args.host, pid, current, query)
                print(f"Verified old menu handle={handle}", flush=True)
                env = os.environ.copy()
                env["WS_MENU_CLEANUP_OUTPUT_DIR"] = str(work / "cleanup")
                run(str(ROOT / "src/platform/ps4/display/shell/cleanup/build.sh"), env=env)
                ps4(args.ps4ctl, args.host, "inject-elf", pid, work / "cleanup/ShellMenuCleanup.elf")
                monitor(args.ps4ctl, args.host, old_elf, current[0], "restored")
                print("Verified old menu callback restored", flush=True)
                send_loader(args.ps4ctl, args.host, args.sdk, work, "unload", handle)
                wait_mapping(args.ps4ctl, args.host, pid, current[0], False)
                print("Verified old menu unmapped", flush=True)
            if not current or old_elf:
                send_loader(args.ps4ctl, args.host, args.sdk, work, "load", menu_name)
                wait_mapping(args.ps4ctl, args.host, pid, menu_name, True)
                print("Verified new menu mapped", flush=True)
            wait_installed(args.ps4ctl, args.host, args.menu_elf, menu_name)
            if candidate is not None and candidate != original: write_config(args.host, candidate)
            if candidate is not None: print("Verified target plugin entry", flush=True)
        except Exception as error:
            failure = args.state_dir / f"failed-deploy-{int(time.time())}"
            failure.parent.mkdir(parents=True, exist_ok=True)
            shutil.copytree(work, failure)
            if candidate is not None and candidate != original:
                try: write_config(args.host, original)
                except Exception as rollback_error: raise RuntimeError(f"{error}; plugin rollback failed: {rollback_error}; diagnostics: {failure}") from error
            raise RuntimeError(f"{error}; plugin entry restored; diagnostics: {failure}") from error
    archive_menu(args.state_dir, args.menu, args.menu_elf, menu_name)
    if args.menu_only: print(f"Deployed active ShellUI menu {menu_name}; target agent was not changed")
    else: print(f"Deployed agent {agent_name} for the target's next launch and active ShellUI menu {menu_name}")


if __name__ == "__main__":
    try: main()
    except Exception as error: raise SystemExit(f"PS4 pair deployment stopped: {error}")
