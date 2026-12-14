# PS4 display development

The PS4 display choice is driven by measured game-memory read latency and visible overlay quality. Game-local scanning avoids cross-process reads. An in-game GNM compositor would also avoid frame transfer; a ShellUI/PUI renderer could display the same shared menu and scene if its update cost is acceptable. The current target PRX is inert on load and has no active presenter or hook. The console crashed and froze after an earlier PayLoader preflight on 2026-11-29, so that route remains retired. The [incident record](../../../../docs/ps4-port-status.md) separates the observed faults from the still-unknown cause.

`build-prx-link-probe.sh` builds a GoldHEN PRX that imports PS4 controller, Gnm flip, and VideoOut flip APIs. It only proves that these imports link and the PRX packages. `module_start` performs no rendering, input polling, or game modification. Do not deploy this probe as an overlay.

`build-menu-link-probe.sh` cross-compiles the actual shared `UiDrawList`, `ControlMenu`, PS4 `PadMenuSession`, and their supporting code as C++17. It links with OpenOrbis libc++ and packages a PRX whose entry point builds one menu frame from a synthetic Touchpad+Options input in memory. It still does not draw to the game display or poll a controller. The build defines `_GNU_SOURCE` to expose the `nanosleep` and `vasprintf` declarations used by the OpenOrbis libc++ headers.

Use the official [OpenOrbis v0.5.4 release](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4) (`toolchain-llvm-18.tar.gz`, SHA-256 `3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526`) and a built [GoldHEN Plugins SDK](https://github.com/GoldHEN/GoldHEN_Plugins_SDK). The source checkout of OpenOrbis alone has no generated library stubs or Linux `create-fself` binary.

```sh
OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK src/platform/ps4/display/build-prx-link-probe.sh
OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK src/platform/ps4/display/build-menu-link-probe.sh
```

The corresponding Make targets are `ps4-prx-link-probe` and `ps4-native-menu-probe` (`ps4-menu-link-probe` is an alias). Pass `OO_PS4_TOOLCHAIN` and `GOLDHEN_SDK` to Make as variables or export them first. `test-ps4-pad` checks controller bit mapping; `test-ps4-menu` drives the same menu with synthetic PS4 and PC inputs and compares rendered pixels, settings changes, and persistence callbacks. `PadMenuSession` reports which menu buttons a future pad hook should consume. It does not intercept or suppress buttons on the console yet. `ps4-probe` and `ps4-runner` are Linux host executables; `ps4-payload-smoke` is a separate freestanding ELF link check.

Output goes to `build/ps4-display-link-probe/` and `build/ps4-menu-link-probe/`. The shared menu and scene currently produce a bounded RGBA8 raster frame. `RuntimeSession` can deliver that frame to a direct in-process sink, while the separately built loopback sink can send it to a ShellUI probe. Neither path has displayed a live the current target frame. At 1920×1080, eight spread-out boxes produced a 6,097,048-byte cropped frame in a host fixture; at the current 30 Hz cap that would send about 183 MB/s before copies and ShellUI texture updates. The bridge therefore needs transport and UI update measurements before it can be selected. [VCFG's in-game overlay](https://github.com/Melnikoff07/vcfg/tree/main/overlay) is an MIT-licensed PS4 compositor reference; its title-specific hooks and 1920×1080 assumptions cannot be copied unchanged.

## Path to the first visible frame

1. Identify the target game's actual GNM submit-and-flip path and its VideoOut buffer format, pitch, tiling, dimensions, addresses, and queue lifetime. Saved import thunks establish candidates but no live frame metadata.
2. Implement a checked, reversible hook at the validated import boundary. The existing GoldHEN SDK detour does not check write permissions or safely relocate all prologues, so it must not be used for this purpose.
3. Add a game-local GPU compositor that consumes shared menu/scene frames, respects actual scanout geometry, and retains frame resources until the GPU is finished. The frame sink already has a direct in-process interface.
4. Load only the finished PRX through a reviewed per-title plugin route after the current loader fault is understood, then confirm a simple visible frame, menu input, teardown, frame cost, and PS4 actor fields on the console.

The import and shared-menu PRXs do not implement these steps. Their build success is not a display or controller runtime result.

The shared Aim and Weapons menu rows remain visible through `PadMenuSession`. Their settings can be changed in the host-side menu test, but no PS4 aim writer or controller injection is connected; aim output remains inert on PS4.

The [ShellUI/PUI widget approach](https://github.com/Zenalios/ps4-thumbgrid-ime/blob/main/shell-overlay/src/main.c) has a guarded, offline-built static bitmap test through a title-specific loader. It has not been loaded on this console. The game-side loopback frame sink and ShellUI receiver are separate experimental components. A single ShellUI PRX could in principle combine PID-targeted game reads with PUI drawing, but its cross-process read latency, input, and live rendering have not been measured. The current default build remains one inert the current target-resident PRX while display placement is evaluated.

## GoldHEN's own labels

The local extracted GoldHEN ELF at `/home/andrew/programs/ps4-goldhen-rebuild/artifacts/goldhen_embedded_b008.elf` has SHA-256 `914700328f77daf77f088d323a63fffdb58304786eac7546aacbbede0f0ea088`. Its section at RVA `0x1fdce`, `Game_Overlay::Update_FPS_Label`, formats `FPS: %.2lf` and calls the common updater at RVA `0x4fc4`. That updater dynamically resolves `FindWidgetByName`, obtains a widget, and invokes Mono property setters. The ELF also contains `Sce.PlayStation.PUI.dll`, `Sce.Vsh.ShellUI.GameLayer`, and `RootWidget` strings. This is strong static evidence that GoldHEN's visible FPS and system-info labels are ShellUI/PUI widgets; `sceVideoOutSubmitFlip` hooking can separately supply the FPS timing. GoldHEN's [public README](https://github.com/GoldHEN/GoldHEN) says the core source is private, so the complete render and hook path is not confirmed. A single target PRX can use a GNM compositor, but it would not literally draw through GoldHEN's FPS label widget path.

GoldHEN [issue #130](https://github.com/GoldHEN/GoldHEN/issues/130) reports crashes when its Game Overlay FPS counter and another `sceVideoOutSubmitFlip` detour coexist. The user disabled the FPS counter and restarted the current target; a read-only FTP check on 2026-11-28 found `FPS_Enabled = 0` and `FPS_Visible = 0`. The detour trace remains blocked by the SDK hook writer even with the FPS counter off.
