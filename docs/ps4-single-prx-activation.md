# One-PRX GoldHEN activation plan

**Status: offline candidate only.** The current `NativeSnapshotProbe.prx` is inert on load. Its runtime requires an in-process frame sink and refuses to start while no game-local GPU compositor is registered. It contains embedded item icons and no ShellUI transport. A 2026-11-29 PayLoader preflight caused a kernel fault, followed by a target game crash and console freeze. This one-PRX activation route is an option rather than a requirement; do not stage or enable it until a reviewed in-game renderer, guarded startup, and safe hook lifecycle exist.

The separate `EarlyPixelDiagnostic.prx` build is an opt-in one-shot timing experiment. Unlike `NativeSnapshotProbe.prx`, its `plugin_load` prepares one static shared-menu frame and attempts guarded VideoOut/GNM hook installation, then logs the first registration and submit events outside the render callbacks. Its first controlled console launch reached `VideoOutPreparationFailed` before hook installation; it is not a continuous renderer and does not change the deployment status of the normal PRX. Do not substitute it for the proposed production `winshipping-game.prx` entry below.

GoldHEN's [plugin repository](https://github.com/GoldHEN/GoldHEN_Plugins_Repository#quick-start) documents loading a PRX under a title-specific `plugins.ini` section when the Plugin Loader is enabled. Its [plugin loader source](https://github.com/GoldHEN/GoldHEN_Plugins_Repository/blob/main/plugin_src/plugin_loader/source/main.c) calls `sceKernelLoadStartModule`, resolves `plugin_load` and `plugin_unload`, and invokes `plugin_load` inside the game process. This is a supported alternative to sending another PayLoader ELF. It avoids cross-process targeting through `ScePartyDaemon`; it does not make an unverified renderer or hook safe.

The eventual single distributable is `/data/GoldHEN/plugins/winshipping-game.prx`. Its entry must perform exact `CUSA07022`, package `05.28`, and internal `43.11-CL-60687381` checks before installing hooks or starting game reads. `module_start` must stay inert because GoldHEN invokes it while loading the module. `plugin_load` may start a worker that waits for a valid game state, then enables the present path. Until that implementation and console proof exist, the plugin must not be activated.

The proposed configuration change is one line under `[CUSA07022]`, with no winshipping entry under `[default]`:

```ini
[CUSA07022]
/data/GoldHEN/plugins/winshipping-game.prx
```

When activation becomes appropriate, first save the console's existing `/data/GoldHEN/plugins.ini` and the original PRX bytes. Use `tools/prepare-ps4-plugin-config.py --input saved-plugins.ini --output candidate-plugins.ini` to create a local candidate. The script preserves other sections and lines, refuses duplicate or conflicting winshipping entries, and never writes to the console. Review the diff and hashes, stage the PRX and candidate with verified readback, and only then enable GoldHEN's Plugin Loader and launch a fully closed target process. Keep GoldHEN's existing `game_patch.prx` and unrelated plugin entries intact. KLog must show the PRX load and guarded `plugin_load` result; visible overlay and controller behavior need separate observation.

Rollback is to remove only the added path from `[CUSA07022]` or restore the exact saved `plugins.ini`, then fully close and relaunch the current target. A failing in-game hook should switch to pass-through and keep its PRX mapped until the game process exits; hot unload cannot be assumed safe while threads or GPU work may still reference its code. If an activation crashes the game, perform the config rollback before another launch. Do not retry the faulting `GamePrecheck` ELF or rely on PayLoader for this path.
