# Independent ShellUI loader

`ShellLoadPayloader.elf` is a small, one-shot GoldHEN PayLoader payload. It runs in the previously observed `ScePartyDaemon` PayLoader context and requests GoldHEN command 6 to load a staged PRX into the already-running `SceShellUI`. The loaded PRX controls whether it installs a hook or draws a widget. The loader itself does not touch the current target or install a hook.

The payload discovers the current source and target PIDs at runtime. It checks its own GoldHEN version and process identity, finds exactly one `SceShellUI` in a bounded ps4debug process list, and checks its title ID `NPXS20001` through ps4debug process info. It repeats target checks immediately before command 6. The command names a process, not a PID, so a ShellUI restart between that final check and the command is still a possible race. The host must verify the current PID and that no matching Winshipping PRX is already mapped before sending it. GoldHEN command 6 from `ScePartyDaemon` was verified with the production menu on 2026-11-30.

Build with a unique basename already staged in the current ShellUI sandbox `Temp` directory:

```sh
PS4_PAYLOAD_SDK=/path/to/ps4-payload-sdk/libPS4 WINSHIPPING_SHELL_PRX_NAME=winshipping-shellui-inert-unique.prx ./src/platform/ps4/display/shell/load/build.sh
```

The PRX path passed to GoldHEN is `/Temp/<basename>`; the host staging path is `/mnt/sandbox/NPXS20001_###/Temp/<basename>`. The build rejects path separators, unresolved imports, non-relative relocations, dynamic dependencies, and more than 16 KiB of per-segment BSS. The target-relative path was the route that previously reached ShellUI `module_start`. The dynamic loader ran on the console on 2026-11-30, selecting `ScePartyDaemon` PID 48 and `SceShellUI` PID 42 without build-time PID inputs. GoldHEN reported a successful module load, and ShellUI logs and mappings confirmed the production menu started. Verify the runtime state before each live send.

Before a live load, build a separate one-shot rollback artifact with the exact positive module handle reported by a successful command 6. This only requests GoldHEN command 7 for the dynamically verified ShellUI and `ScePartyDaemon` source after the same identity checks. It does not call any widget or hook routine. Active ShellUI resources require the checked cleanup helper before unload, and this payload cannot verify the target module's handle-to-name mapping atomically.

```sh
PS4_PAYLOAD_SDK=/path/to/ps4-payload-sdk/libPS4 WINSHIPPING_EXPECTED_MODULE_HANDLE=123 ./src/platform/ps4/display/shell/load/build-unload.sh
```

The build writes `build/ps4-shell-load/ShellUnloadPayloader.elf` separately from `ShellLoadPayloader.elf`. Its command-7 result must be checked in KLog and by verifying the PRX is absent from the live ShellUI maps; a returned status alone does not prove that a mapped module was removed. Both payloads disable SSE/AVX and check the linked disassembly for aligned SIMD memory instructions because an earlier misaligned PRX entry crashed on `movaps`.

An inert probe load does not create an overlay. The production `WinshippingShellMenu.prx` resolves `Application.Update` in the current ShellUI process and installs a checked callback after loading. On 2026-11-30, a cleanup, unload, and second load completed with a new PRX base and a running callback. Each new ShellUI PRX still needs cleanup and unload or a ShellUI restart; uploading a different file does not replace a mapped module.
