# PS4 target game control

`tools/ps4_game_control.py` targets only the current target `CUSA07022`. It checks the current foreground title and process identity through ps4debug before changing anything. `status` is read-only. `probe`, `start`, and `stop` build a small one-shot ELF pinned to the current source PID; without `--execute`, they only build and inspect it. `restart --execute` performs a verified stop followed by a verified start.

The ELF resolves Sony's system-service launch and close exports from modules already mapped in its source process. It checks the source process name and title, verifies each resolved function lies inside its module's executable range, and returns counters and API results in a fixed-size struct. It does not listen on a network port, persist across process restarts, change `plugins.ini`, or touch the game executable. ps4debug's ELF RPC injection does leave a small mapping in the source process until that process exits.

## Live findings and current gate

The first implementation ran from `SceShellUI`. Its read-only probe resolved all four required exports. Two `sceSystemServiceKillApp` calls returned `0`, and each verified target process exited. Two `sceSystemServiceLaunchApp` calls eventually returned app IDs and created verified new target processes. The API could take more than 60 seconds to return after a title launch, so the host now treats the new, identity-checked target process as the start event and reports when the API result is still pending.

ShellUI changed PID after those launches, and a ShellUI coredump was created during the first cycle. The console subsequently displayed a database-corruption warning and began a rebuild. The evidence does not establish whether ShellUI's crash was caused by the launcher call, the ps4debug injection, the existing ShellUI overlay, or their interaction. The ShellUI execution path is retired.

The replacement ELF is pinned to `ScePartyDaemon` (`NPXS21002`) and firmware 14.02. Its image builds and passes static checks, but it has **not** been injected or used to control the game. The host also checks the daemon's executable mapping before and after injection and restores the original RX protection if ps4debug changed exactly that mapping to RWX. Do not treat its launch or close path as live validated. Wait for the database rebuild and a normal home screen before any active probe, and keep the exact current source PID check. A failed or changed source process is a stop condition, not a reason to retry blindly.

## Commands

```sh
python3 tools/ps4_game_control.py status --host 192.168.40.119
python3 tools/ps4_game_control.py probe --host 192.168.40.119
python3 tools/ps4_game_control.py probe --host 192.168.40.119 --execute
python3 tools/ps4_game_control.py start --host 192.168.40.119 --execute
python3 tools/ps4_game_control.py stop --host 192.168.40.119 --execute
python3 tools/ps4_game_control.py restart --host 192.168.40.119 --execute
```

The host must be able to reach ps4debug TCP port 744. On the current VLAN this requires a temporary router rule restricted to the host and console; the diagnostic rules used during development were removed after testing. No permanent router access rule was installed.

The build uses `PS4_PAYLOAD_SDK` when supplied, otherwise the local payload SDK under `~/programs/ps4-goldhen-rebuild/deps/ps4-payload-sdk/libPS4`. It rejects unresolved imports, unsupported relocations, dynamic dependencies, aligned SIMD memory instructions, and excess BSS. `tests/ps4_game_control_test.py` covers the host's title/PID checks, result identity, and the asynchronous launch observation path.
