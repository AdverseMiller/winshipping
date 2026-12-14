# ShellUI manual triggers

**Retired:** Both trigger build scripts now fail before producing an ELF. The current ShellUI PRX no longer exports the manual delegate entry points. The first trigger was injected on 2026-11-28, but no PRX load or callback was verified; later diagnostics and an opt-in startup delegate path crashed ShellUI. The commands below record the old experiment and are not a current activation procedure. See the [activation evidence](../../../../../../docs/ps4-activation.md).

The retired freestanding ELFs were manual controls. Neither ran at PRX startup. `ShellDispatchTrigger.elf` requested a load of exactly `/data/winshipping_shellui_probe.prx` into the current `SceShellUI` process through GoldHEN command 6 and called `shell_probe_enqueue_log` once only after its checks passed. `ShellAction-*.elf` operated only on the module handle and name reported by that first trigger. The former action build accepted `log`, `bitmap`, `hide-bitmap`, `receiver-start`, `receiver-stop`, and `unload`. Bitmap and hide used the now-unlinked managed delegate dispatcher. The current PRX does not export those callbacks.

Both triggers check their own build-pinned PID, GoldHEN SDK version `0x00000100`, and GoldHEN process name/title `SceShellUI`/`NPXS20001` before acting. Their GoldHEN calls now use the SDK's indirect syscall 0 convention and reject carry-set results; this change is build-tested only. The action trigger also requires the pinned handle to appear in the loaded module list, requires the exact module name reported by the first trigger, and resolves every expected PRX export from that handle. It rejects exports outside that module's code range or duplicate export addresses. `ps4ctl info` does not provide ShellUI's package version, so no unverified ShellUI version is baked into these gates. A firmware change or new ShellUI process warrants fresh review even if the identity gates pass.

The former build required the ps4-payload-sdk `libPS4` linker script. The historical sequence began by checking `ps4ctl status`, obtaining a fresh ShellUI PID with `ps`, checking `info <pid>` for the process name/title, and starting a separate KLog capture. The commands that follow are retained for incident review only:

```sh
PS4CTL=/home/andrew/programs/ps4-remote-workflow/ps4ctl
PS4_HOST=<fresh-console-address>
SHELL_PID=<fresh-SceShellUI-pid>
"$PS4CTL" --host "$PS4_HOST" status
"$PS4CTL" --host "$PS4_HOST" ps
"$PS4CTL" --host "$PS4_HOST" info "$SHELL_PID"
"$PS4CTL" --host "$PS4_HOST" stage build/ps4-shellui-probe/ShellUiProbe.prx --remote /data/winshipping_shellui_probe.prx
PS4_PAYLOAD_SDK=/home/andrew/programs/ps4-goldhen-rebuild/deps/ps4-payload-sdk/libPS4 WINSHIPPING_EXPECTED_SHELL_PID="$SHELL_PID" src/platform/ps4/display/shell/trigger/build.sh
"$PS4CTL" --host "$PS4_HOST" info "$SHELL_PID"
"$PS4CTL" --host "$PS4_HOST" inject-elf "$SHELL_PID" build/ps4-shellui-trigger/ShellDispatchTrigger.elf
```

Staging uses FTP size and SHA-256 readback, and refuses to overwrite different bytes at the fixed remote path. Stop if that path already contains a different build. `inject-elf` accepting bytes is not evidence that `_start`, PRX load, or the managed callback succeeded. Require KLog lines for `loaded module=<handle> name=<name>`, `manual log callback once ... result=0`, and `Mono main thread match=1` before any bitmap or receiver action. Stop if metadata lookup fails, the callback does not run, or the module name is empty or longer than 31 characters.

For each later action, use the exact logged handle/name, recheck that the PID and title still match, and compile a separate ELF. For example, the static bitmap test is:

```sh
SHELL_MODULE=<handle-from-that-load>
SHELL_MODULE_NAME=<name-from-that-load>
"$PS4CTL" --host "$PS4_HOST" info "$SHELL_PID"
PS4_PAYLOAD_SDK=/home/andrew/programs/ps4-goldhen-rebuild/deps/ps4-payload-sdk/libPS4 WINSHIPPING_EXPECTED_SHELL_PID="$SHELL_PID" WINSHIPPING_EXPECTED_SHELL_MODULE="$SHELL_MODULE" WINSHIPPING_EXPECTED_SHELL_MODULE_NAME="$SHELL_MODULE_NAME" WINSHIPPING_SHELL_ACTION=bitmap src/platform/ps4/display/shell/trigger/build-action.sh
"$PS4CTL" --host "$PS4_HOST" inject-elf "$SHELL_PID" build/ps4-shellui-action/ShellAction-bitmap.elf
```

Require an action KLog `result=0`, a `manual show result=0`, and visible static image before proceeding. Build and inject `WINSHIPPING_SHELL_ACTION=hide-bitmap` with the same pinned values, then require `manual hide result=0` and visible removal. Next, `receiver-start` should report a listener on `127.0.0.1:35679`; only then may the separately reviewed game-side one-frame sender run. The game frame must be seen and its KLog result checked. Finally invoke `receiver-stop` and require its UI cleanup to complete with result `0`; a `1` means wait for the pending callback and retry stop. Invoke `hide-bitmap` if a static image remains. Invoke `unload` only after stop and hide have completed; `module_stop` refuses unload if the receiver, a callback, or a bitmap is still active. A negative stop or hide result is a reason to leave the PRX loaded until ShellUI restarts. No console stage, load, injection, bitmap, or receiver test has been performed here.

The static bitmap test has its own compiled pixels and needs no asset transfer. Item icon parity in a later game frame needs the contents of `build/ps4/winshipping-assets.tar` under `/data/GoldHEN/winshipping/item-icons` (`catalog.tsv` and 588 `.rgba` files). `ps4ctl stage` cannot extract a tar remotely; [stage-ps4-assets.sh](../../../../../../tools/stage-ps4-assets.sh) validates the archive and uses its FTP staging library to upload each extracted file, with the catalog last. The default `--dry-run` previews the exact destinations without network writes. For a future approved run, use `tools/stage-ps4-assets.sh --host "$PS4_HOST" --dry-run`, review the count, bytes, hash, and paths, then use `tools/stage-ps4-assets.sh --host "$PS4_HOST" --apply`. The uploader creates only `/data/GoldHEN/winshipping` and its `item-icons` child, refuses different existing bytes by default, and retains a backup if explicitly run with `--overwrite`. Missing or inaccessible `/data/GoldHEN` stops the upload. Merely placing the tar in `/data` does not satisfy the game PRX's asset path.

Every trigger build rejects unresolved imports and relocation types unsupported by ps4debug-NG. The build artifacts are host-side evidence only; actual GoldHEN module naming, managed callback dispatch, UI appearance, loopback transfer, and cleanup remain live proof gates.
