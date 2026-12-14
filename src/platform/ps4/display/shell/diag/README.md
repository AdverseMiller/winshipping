# Retained texture upload diagnostic

This is a separate ShellUI PRX build. It tests whether `Texture2D.SetPixels(int, UnmanagedBuffer)` can repeatedly update one displayed texture without exhausting `ScePsmResourceHeap`. It does not include the Winshipping menu, game reader, raster receiver, or production rendering code. The first live build failed before drawing because `ImageAsset(Texture)` registered against ShellUI's zero-budget default asset manager. This revision uses the file-backed asset path already exercised by the menu.

The diagnostic creates and verifies its own transparent 256×128 PNG at `/Temp/wsui-texture-diag-seed-256x128-v2.png`, then loads it through an 8 MiB custom `AssetManager`. The resulting texture, `ImageAsset`, and `ImageBox` stay retained on ShellUI's verified Mono UI thread. Its 128 KiB native pixel buffer stays at a fixed address. A moving gold and cyan bar updates at 10 Hz for at most 120 successful uploads. It stops on the first failed upload. The widget is then removed, its parent is checked, and the Mono roots are released. The existing Application.Update hook is restored by the worker after cleanup. If cleanup cannot be verified, the hook and PRX stay pinned instead of unloading an object that ShellUI may still use.

Build with fresh ShellUI pins obtained from the current process, using the same checked hook procedure as the existing ShellUI probe:

```sh
WINSHIPPING_SHELL_TEXTURE_DIAG=1 WINSHIPPING_SHELL_EXPECTED_SHELL_PID=42 WINSHIPPING_SHELL_EXPECTED_UPDATE_ENTRY=0x... WINSHIPPING_SHELL_EXPECTED_GOLDHEN_TARGET=0x... OO_PS4_TOOLCHAIN=/path/to/OpenOrbis GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK src/platform/ps4/display/shell/build.sh
```

The output is `build/ps4-shell-texture-diag/ShellTextureDiag.prx`. The build rejects menu and receiver mode. The PRX does not run its test from `module_start`; it waits for the existing delayed, pinned hook install. It exports `g_shellTextureDiagStats`, whose `state` is 0 pending, 1 running, 2 complete, and 3 failed. `updates` counts successful uploads; `uploadFailures` counts failed `SetPixels` calls; `lastResult` records the last negative stage code. `textureMemoryBytes` is the size reported for this one texture by `PixelBuffer.GetMemorySize`, not free heap space or cumulative allocation. KLog emits creation, each tenth upload, upload failures, cleanup, and hook restoration.

For an approved live test, use the read-only monitor before, during, and after the diagnostic:

```sh
python3 tools/ps4_shell_texture_monitor.py --baseline-only --samples 1
python3 tools/ps4_shell_texture_monitor.py --elf build/ps4-shell-texture-diag/ShellTextureDiag.elf --module EXACT-STAGED-BASENAME.prx --samples 20 --interval 1
python3 tools/ps4_shell_texture_monitor.py --baseline-only --samples 1
```

This test distinguishes a working bounded update path from a path that fails under modest repetition. Even 120 successful uploads do not prove the native backing was reused; the firmware exposes no free `ScePsmResourceHeap` counter in the inspected Core API. Correlate KLog errors and PSM heap maps with the per-update results. The diagnostic deliberately does not call `Texture.Dispose` immediately after removing the ImageBox because PUI may still have an in-flight render reference; the normal managed lifetime releases it later.

No console launch is part of the offline build. For rollback after an approved live run, verify the exported hook state is restored and `cleanupPending` is zero, then remove the staged diagnostic PRX and its loader entry. The 256×128 seed can be removed from `/Temp` after the diagnostic PRX is unmapped; it is never overwritten if its bytes differ. If the hook is still installed or cleanup is pending, keep the PRX mapped and use the existing manual hide/remove path or restart ShellUI through the normal console UI before deleting the file.
