# winshipping

C++ UE5 trainer for the author's own testing game, with on-screen player, loot, chest, and vehicle indicators plus optional aim assist. The project supports authorized debugging and reverse-engineering in that game. The [documentation overview](docs/README.md) links to build-specific research and validation records.

The PC backend targets the `win-gaming` Windows VM and reads QEMU guest RAM through the native memory implementation used by Vancar. The Linux build runs externally with an X11 overlay and XTest mouse input. The default PS4 build draws the shared `ControlMenu` through ShellUI and links a read-only local ps4debug syscall reader for the current target. The former in-game GNM implementation remains available through `make ps4-production`.

A live full-menu run remained visible and responsive during about 30 seconds of navigation using retained direct texture updates. A sustained 60 Hz rate has not been measured. See the [ShellUI menu notes](src/platform/ps4/display/shell/menu/README.md), [texture update evidence](docs/ps4-shell-texture-update.md), [reader benchmark](docs/ps4-syscall-reader-benchmark.md), and [activation record](docs/ps4-activation.md).

## Configure

The PC executable name is configured in `src/platform/pc/Config.hpp`:

```cpp
inline constexpr std::string_view TargetProcessName = "FortniteClient-Win64-Shipping.exe";
```

## Build

```sh
make pc
make linux
make ps4 OO_PS4_TOOLCHAIN=/path/to/OpenOrbis GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK WINSHIPPING_SHELL_EXPECTED_SHELL_PID=<live-pid> WINSHIPPING_SHELL_EXPECTED_UPDATE_ENTRY=<verified-entry> WINSHIPPING_SHELL_EXPECTED_GOLDHEN_TARGET=<verified-target>
make ps4-inert OO_PS4_TOOLCHAIN=/path/to/OpenOrbis GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK
make ps4-early-pixel-test OO_PS4_TOOLCHAIN=/path/to/OpenOrbis GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK
make ps4-host
make -j4 test-pc test-ps4
```

`make` builds both the PC executable at `build/winshipping` and the Linux executable at `build/winshipping-linux`; `make pc` or `make linux` builds either one alone. The Linux target requires development packages for X11, Xrender, Xfixes, Xcomposite, XTest, and Xext. `make linux-memory-driver` builds the direct Linux memory module. `make ps4` packages the independent ShellUI menu and read-only target scanner at `build/ps4-shell-menu/WinshippingShellMenu.prx`. It shows **Waiting** until a supported game world is available, then samples game memory through ps4debug syscall 258. The existing in-game GNM implementation remains available explicitly through `make ps4-production`; it is no longer the default build. The ShellUI PRX requires a freshly verified ShellUI PID and the GoldHEN `Application.Update` entry and target addresses at build time. Its controller refresh editor defaults to 60 Hz on PS4 and is capped at 60 Hz. A live direct-texture menu test showed stable navigation without flicker; its cumulative frame counters do not establish a sustained refresh rate. See the [texture update evidence](docs/ps4-shell-texture-update.md). `make ps4-inert`, `make ps4-ingame-link-check`, and `make ps4-host` retain their diagnostic purposes.

`make ps4-early-pixel-test` builds a separate `build/ps4-early-pixel-test/EarlyPixelDiagnostic.prx`. Its GoldHEN `plugin_load` starts a bounded worker that checks the exact game and required VideoOut/GNM imports before making one guarded activation attempt with a static frame from the shared PS4 menu. Its own diagnostic state remains readable from the PRX if KLog misses a message. This target does not start the actor scanner, controller menu loop, or repeated rendering. Fourteen controlled console launches established the import path and active Neo surface format. The thirteenth rewrote one submit and observed body-completion EOP labels; the fourteenth used 90 distinct pinned resource sets and produced a user-visible four-color marker. Read-only scanout samples captured the marker during the burst and none before or after. The production ring has now shown and retired frames on the console, but sustained display after its latest fixes still needs a live check. See the [native game probe notes](src/platform/ps4/game/README.md) and [PS4 status](docs/ps4-port-status.md).

A 2026-11-29 PayLoader preflight caused a kernel fault and was followed by a game crash and console freeze. The user recovered the console with a power cycle. The preflight remains disabled for routine builds. The later shared ShellUI menu was loaded and checked through live module counters, and the user confirmed its appearance and category navigation on the console. See the [incident and activation record](docs/ps4-activation.md).

The shared interfaces are [ProcessMemory](src/memory/ProcessMemory.hpp), [InputState](src/platform/InputState.hpp), and [OverlayBackend](src/platform/OverlayBackend.hpp). The PC entrypoint, VM attachment, evdev input, TU104 display, and offset profile are under [src/platform/pc](src/platform/pc). The Linux process reader, X11 overlay and input, and external runtime are under [src/platform/linux](src/platform/linux). The independent PS4 ShellUI adapter is under [src/platform/ps4/display/shell](src/platform/ps4/display/shell); it uses the shared [ControlMenu](src/ui/ControlMenu.cpp), PS4 pad session, and read-only cross-process game scanner. The earlier game-side GNM presenter remains under [src/platform/ps4/game](src/platform/ps4/game) and is not activated by the ShellUI menu build.

The ShellUI menu polls the PS4 pad and renders the same sidebar, rows, color picker, font, and controller controls as the older in-game menu. It loads `/data/GoldHEN/winshipping/config.ini` at startup, passes effective settings to its read-only game scanner, and saves changes after 500 ms without another setting change; shutdown flushes a pending change. Its PS4 writer preserves the existing file owner and mode 0600, verifies a temporary file, then atomically replaces the config. A live PS4 save and reload preserved the enabled FOV circle, and the user confirmed it remained visible. The PC path remains under the user's XDG or home config directory. PS4 aim options have no output path; the PS4 memory adapter rejects writes.

The build uses a C++17 compiler, C compiler, libvirt headers/library, and Linux VFIO headers. It builds the same retained display-plane backend and CPU rasterizer as Vancar. No memflow source, plugins, Cargo build, external BAR1 launcher, or separate overlay process is required.

The default optimization flags are `-O3 -ffast-math -march=native`, the Clang-supported equivalent of `-Ofast`. The finite-value checker is compiled separately with normal floating-point rules so malformed guest values still fail validation.

The native QEMU attachment needs access to the VM process, its memory, and VFIO descriptors. Run with sufficient host privileges for those resources:

```sh
/bin/csu ./build/winshipping
```

The default launch is equivalent to `--smoothing 34 --ignore-isabot --boxes --weapon-smoothing sniper=1 --weapon-smoothing shotgun=9 --aim-mode memory`. The Windows guest must be running, but the current target can be closed when winshipping starts. The retained overlay, keyboard input, and menu initialize immediately; the terminal and menu show a waiting state until a validated target process appears. Winshipping refreshes the Windows process list every two seconds, attaches when the game starts, clears actor and pickup caches when it exits, and attaches again to a later instance without restarting. It also refreshes the attachment after three seconds without a usable actor snapshot, including snapshots where present pawns have unreadable roots. `make test-retained test-native test-menu test-items test-mouse` runs retained-plane, native-memory, menu, item-overlay, and mouse-motion tests without starting or changing the guest. One-shot probes such as `./build/winshipping --offset-probe` still require an active game process.

## Linux external platform

Run the Linux executable in an X11 session with `DISPLAY` set and a compositing manager active. It places a transparent, click-through window over the selected game window and sends mouse movement through XTest. Right Shift opens the shared menu; aim output stays in X11 mouse mode. Linux and the QEMU PC build share `$XDG_CONFIG_HOME/winshipping/config.ini`, or `~/.config/winshipping/config.ini` when `XDG_CONFIG_HOME` is unset. Linux preserves the saved PC aim-output choice while using X11 mouse output at runtime.

Build and load the direct memory module for the running kernel before attaching to the game:

```sh
make linux-memory-driver
/bin/csu /usr/bin/env -a insmod /usr/bin/kmod "$PWD/src/platform/linux/memory/driver/winshipping_mem.ko"
./tools/linux-call-bp-probe/module.sh build
./tools/linux-call-bp-probe/module.sh load
```

```sh
./build/winshipping-linux --overlay-only --window-title Fortnite
/bin/csu /usr/bin/env DISPLAY="$DISPLAY" XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" XDG_CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME/.config}" "$PWD/build/winshipping-linux" --debug
```

The first command exercises the shared menu without reading a game process. The second attaches to the protected Proton game through `/dev/winshipping_mem`; `csu` grants access to the root-only device and keeps X11 authentication and the user's config directory available. The default process scan also tries the `_EAC_EOS.exe` variant when the ordinary Shipping process is absent. Use `--pid PID` to select a specific instance, `--process-name NAME` when the same supported game build has a different process name, `--window-id XID` to select a specific X11 window. Run `./build/winshipping-linux --help` for the complete option list. The Linux monitor reads through the direct module. Its current offset profile targets target build 44.00 CL-61384392; a different game build needs separately verified offsets.

For a new machine, follow the [Linux quick start](docs/linux-quick-start.md) to build and load both drivers before launching the monitor.

The Linux Misc menu has **Vehicle chest flight**, **Vehicle fly (test)**, and **Fly speed**. The first mode scans unopened loaded chests and commands the associated vehicle toward one. The second uses **W/S** for forward/backward and **A/D** for left/right relative to the camera's horizontal facing, **Space** to rise, and **Left Shift** to descend. Diagonals keep the selected speed; releasing all movement keys commands zero velocity. Movement pauses while the menu is open or the game window is unfocused. **Right Shift** retains the menu shortcut. Both modes use the PS4 velocity planner and call `PrimitiveComponent.SetPhysicsLinearVelocity` through the Linux reflected-call bridge on the main loop. The call is synchronous and can delay overlay updates until it returns. The call driver above must match the running kernel and be loaded for flight. Flight switches start off on every launch, regardless of saved config. Disabling flight sends a zero-velocity call while the same vehicle is still controlled. In a live 44.00 push-cannon test, the corrected vehicle association and control rotation allowed flight, but the cannon rolled. The PS4 leveling path uses `PrimitiveComponent.SetAngularDamping(100)` and restores the original value afterward. On this Linux target, the getter returned the original value 0, while the setter's native thunk was mapped `---s` and its reflected-call preflight rejected it. Linux therefore does not apply cannon damping, collision-response, or iterative-teleport options.

`make stage-linux-agent` builds `build/libwinshipping-agent.so` and copies it to the printed `/tmp/winshipping-agent-UID/libwinshipping-agent.so` path, which a separate game account can read without access to your home directory. Set the game launcher's environment to `LD_PRELOAD=/tmp/winshipping-agent-UID/libwinshipping-agent.so`, replacing `UID` with the number printed by `id -u`, then launch the game. For a Steam launch option, use `LD_PRELOAD=/tmp/winshipping-agent-UID/libwinshipping-agent.so %command%`. Restage after rebuilding the library or rebooting the host. The library activates only when the process command line names `FortniteClient-Win64-Shipping.exe` or `FortniteClient-Win64-Shipping_EAC_EOS.exe`. With `--debug`, the external program checks its PID-specific local socket every two seconds and prints `agent=connected (reflection unavailable)` after a successful ping. To check loading without X11 or the memory device, run `/bin/csu ./build/winshipping-linux --agent-status PID` with the game PID. The socket accepts only the same user or root and the client verifies that the server PID is the attached game PID. `make test-linux-agent` checks preload activation and the command boundary locally. This library remains a diagnostic transport; it does not implement the reflected-call execution used by vehicle flight. The bridge uses a separate Linux driver and a validated game-thread safe point. The game must be restarted with the launch option for the library to load. Proton launch environments may filter `LD_PRELOAD`, so the current build still needs an actual game launch to verify loading there.

`make build/linux-direct-memory-test` builds the direct device test; run it through `csu` after loading the module. It checks batched reads, a write to its own process, and a read after remapping the same address. `make test-linux-x11` tests menu rendering on an X11 display with a compositor. The old mapper remains available for separate diagnostics through `make linux-mapper-helper`, `make test-linux-memory`, and `make test-linux-mapper-live`; the Linux monitor no longer uses it.

## PC display menu

Right Shift opens or closes the display menu. Tab switches between the category sidebar and its settings, remembering the last selected option in each category. With the sidebar focused, Up/Down selects Aim, Weapons, Visuals, Vehicles, Blacklist, Misc, or Keywords. With settings focused, Up/Down selects an option and Left/Right changes its value. Enter or Space also toggles switches and choices or opens the color palette. On numeric sliders, Enter/Space increases the value and Shift+Enter/Space decreases it; Enter toggles optional weapon-smoothing overrides, while Space or Left/Right adjusts them. On color rows, Left/Right cycles presets and Enter/Space opens the palette for mouse selection. In Misc, click Overlay refresh rate or select it and press Enter/Space, then type 1–1000 Hz; Enter saves and Escape cancels. The default is 360 Hz, matching the previous 2,778-microsecond overlay interval. Home returns to the sidebar, and Escape closes the palette or returns to the sidebar. Mouse clicks and slider dragging also work. Feature keys are suppressed while the menu is open. The menu uses Inter under its SIL Open Font License; see `assets/fonts/OFL.txt`.

The menu layout and pixel cache refresh at 5 Hz while open; key presses, mouse actions, and connection changes refresh it immediately. Boxes and other indicators continue at the configured overlay refresh rate. The retained plane keeps unchanged menu pixels and updates only the dynamic pixels that move beneath them.

On a multi-monitor guest, pass `--display-head N` to select NVIDIA display head `N` (0 through 7) when automatic selection targets another monitor. The backend checks that the requested head is active before changing the display plane. On the current `win-gaming` setup, the game monitor is head `0` with a `0xd1` main-plane format, so launch with `/bin/csu ./build/winshipping --display-head 0`. The compositor keeps its own A8R8G8B8 surface while accepting that main plane as a color-pipeline reference.

Menu changes take effect immediately and are saved in `$XDG_CONFIG_HOME/winshipping/config.ini`, or `~/.config/winshipping/config.ini` when XDG_CONFIG_HOME is unset. When a root-run binary is owned by a regular user, the default path uses that owner's home directory so changes survive launches with different `HOME` values. Startup prints the selected path. Saved values load on the next launch; explicit command-line values override them for that launch. An old `aim.ground_item=true` setting enables the replacement ground-loot overlay unless `visuals.items` is explicitly set. `--no-menu` disables the display menu. `--read-only` disables the menu, boxes, skeletons, llama, item, chest, vending, and vehicle indicators, possible chest sites, the FOV circle and targeting for a diagnostic run. The Misc tab's **Possible chest sites (debug)** option, or `--debug-chest-sites`, marks streamed buried-chest sand spawners in amber; these are possible sites, not confirmed Sprite Chests.

`--aim-mode mouse` sends relative events through the host evdev mouse that libvirt already passes to this VM. It applies to pawn targeting, uses the same target selection and smoothing as memory mode, and does not write controller rotation while active. Winshipping finds the relative mouse from the live domain XML; use `--mouse-evdev PATH` if more than one is configured. It checks for QEMU's mouse grab before each write and refuses movement when the guest has released the mouse. Each movement is one kernel evdev write; no per-movement QMP request or shell command is used. `--mouse-degrees-per-count` adjusts the conversion from desired camera rotation to relative mouse counts (default `0.05`, range `0.001` through `0.2`). Tune it to the guest game's mouse sensitivity. For this VM, run `/bin/csu ./build/winshipping --display-head 0 --aim-mode mouse`.

For a manual mouse-motion sample on the current SINOWEALTH mouse, run `/bin/csu ./build/mouse-capture --device /dev/hidraw4 --output /tmp/winshipping-manual-mouse.csv --duration 120`. The tool checks the HID report descriptor before decoding, reads raw reports alongside QEMU's evdev grab, and creates a mode-0600 CSV containing only elapsed nanoseconds and relative X/Y counts. It does not record buttons, scroll events, or absolute positions, and it never sends mouse events. `/bin/csu` creates a root-owned file; use `/bin/csu chown "$USER:$USER" /tmp/winshipping-manual-mouse.csv` when the capture ends if you want to read it as your account. The `hidrawN` number can change after reconnecting the device; match its sysfs parent to the mouse evdev device before rerunning. The capture can measure manual timing and movement shape, but does not establish whether generated movement is accepted by the game.

With the game closed, `/bin/csu ./build/mouse-pattern-test --output /tmp/winshipping-mouse-pattern.csv` sends a bounded diagnostic movement pattern through the same `MouseMotion` and `EvdevMouse` code as mouse aim. It uses the normal smoothing value of 34, the default 0.05 degrees per count, and the overlay's nominal 2778-microsecond loop interval. It sends no clicks, stops if QEMU has not grabbed the mouse, returns zero net counts when possible, and saves a mode-0600 CSV of host send times and counts. The mouse moves for about six seconds; use a fresh output filename for each run and change ownership with `/bin/csu chown "$USER:$USER" FILE` after it finishes. This exercises the input path without running target selection or measuring the game's live workload.

`--no-pause` asks the retained-plane backend to keep the VM running through overlay setup, display transitions, and cleanup. It is a launch option and is not saved in the menu config.

Pass `--vehicle-smoothing FLOAT` to use a separate normal-aim smoothing value while the local pawn has a non-null `APlayerPawn::CurrentVehicle`. For example, `--smoothing 11 --vehicle-smoothing 5` uses `11` on foot and `5` as either a driver or passenger. The option is disabled when omitted, so it adds no vehicle-state reads to the normal polling path.

Pass repeatable `--weapon-smoothing TYPE=FLOAT` options to override normal-aim smoothing for the weapon currently held. For example, `--weapon-smoothing rifle=7 --weapon-smoothing shotgun=3 --weapon-smoothing sniper=12` leaves every unspecified weapon on the ordinary on-foot or vehicle value. Supported types are `pistol`, `shotgun`, `rifle`, `smg`, `sniper`, `launcher`, `bow`, `minigun`, `melee`, `utility`, `unarmed`, and `unknown`; `other` is accepted as an alias for `unknown`. If the same type appears more than once, the last value wins. A weapon override takes precedence over `--vehicle-smoothing` because it is more specific. Detection and its extra reads are disabled unless at least one weapon override is configured.

AI-controlled match participants are included in actor output, aim selection and boxes by default. Pass `--exclude-isabot` to filter every player state marked by `APlayerState::bIsABot`, including fully functional match bots rather than only creative-map dummy pawns.

Pass `--ignore-teams` to allow aim selection, boxes, and skeletons to consider pawns on the local team. The local pawn itself remains excluded. Team filtering remains enabled by default.

Enable **Ignore downed** in Aim or pass `--ignore-downed` to skip knocked players during aim selection. `--include-downed` restores the default. The setting is saved with other menu options.

Boxes are enabled by default; pass `--no-boxes` to disable them. They project each eligible pawn through the live camera into the retained plane's current viewport. Visible targets are green and occluded targets are red by default according to the `LastRenderTimeOnScreen` recency predicate. Downed or knocked targets are orange by default, regardless of visibility. All three colors can be changed in the menu. The downed state comes from `AFortPawn::bIsDBNO` at byte `0x892`, bit 7, in the [43.00 validation record](docs/target-43.00-test-status.md). The host creates a GPU-local display plane through the same in-process Vancar backend, verifies the NVIDIA RM free range before using it, paints through a sparse BAR1 mapping, and restores display state on shutdown. Setup, transitions, and cleanup may briefly pause the VM. The backend has a validated TU104 Turing profile and an experimental AD104 Ada profile; unsupported chipsets fail closed. There is no guest overlay process, injected module, graphics hook, or scanout backbuffer repaint loop.

Pass `--bones` or enable Player skeletons in Visuals to draw a 16-joint target skeleton independently of boxes. `--no-bones` disables it; the default is off. Skeletons use the same eligible pawns, visibility and downed colors, team filter, and display plane as boxes. Bone transforms are read at the 16 ms actor refresh rate, while their cached world positions are projected at the display rate. The resolver validates a known reference-parent profile against the selected mesh asset and the pose count, rechecks the reference headers and payload, and skips unknown rigs, unsupported leader-pose state, failed reads, or changing metadata. The 43.00 name-decoding proof identifies head index `68` on the active 135-bone rig and `66` on the alternate 133-bone rig; torso remains `3` (`spine_01`). These are separate verified profiles, not a universal index for every mesh. The final read-only lobby probe resolved one skeleton with 15 projected links and one box using an independently identified real pawn in its host-only test snapshot. See [43.00 test status](docs/target-43.00-test-status.md) for that proof scope and the remaining in-match checks.

Add `--debug` alongside `--boxes` for one-second actor/projection diagnostics and retained-frame counters. Box projection is capped at 360 Hz; the retained plane updates on submitted frames. It retries when the display state is temporarily unavailable and obtains the current resolution from the selected display head.

Player rectangles come from a stable world-space capsule centered on the actor
root rather than doubling the vertical screen-space difference between a head
bone and the root. Eight capsule-bound corners are projected, and only the
resulting width and height receive a short 20 ms smoothing filter. This avoids
the head/root projection collapsing under steep viewing angles while leaving
the current screen-space center responsive to camera motion. Box eligibility validates actor-root and mesh identity; aim and skeleton
resolution separately require a supported, coherent bone profile.

The five closest resolved pawns are printed by default, sorted by three-dimensional distance from the local pawn and excluding the local pawn itself. Pass `--print-actors` to expand the table to every resolved pawn.

## DTB handling

The native attachment finds the Windows kernel CR3 in guest low memory, validates `ntoskrnl.exe`, and enumerates processes and modules without memflow. For the protected target process it:

1. Masks non-address bits from the reported process DTB/CR3.
2. Requires the candidate DTB to translate the target image to an `MZ`/`PE` header, read target world, and map the local controller and its vtable through the candidate process view. The vtable entry is checked as a user code address; function addresses need not be eight-byte aligned.
3. Reuses `/tmp/winshipping-dtb-v1.cache` only when the process identity, image base, and reported DTB match and the candidate passes those live-object checks.
4. Scans guest-physical PML4 pages for PE-valid candidates if the reported and cached DTBs fail, then selects only a candidate that also passes the live-object checks.

Process selection verifies the complete executable name through the guest PEB loader entry or process image path when readable. Some protected game processes expose a valid image and DTB while their PEB is unavailable through that view. In that case, winshipping accepts a single remaining truncated-name candidate only after the current target `GEngine -> GameViewport -> World -> GameState -> PlayerArray` layout validates. A candidate with a different readable executable name, such as the EAC launcher, is excluded. Multiple unverified candidates leave attachment pending, and the waiting message reports each rejection stage.

## Runtime performance

The monitor uses separate rates for input, world data, vehicle state, weapon state, box projection, llama markers, and terminal output. The idle loop polls one complete native Windows keyboard snapshot every 8 ms rather than issuing one guest read per key. Full PlayerArray/world discovery and box eligibility refresh every 16 ms, but the cached renderable targets' mesh transforms and visibility timestamps refresh in one lightweight scatter batch every 4 ms. Box eligibility uses the validated actor root and mesh identity rather than a skeletal head transform, because distant skeletal LOD updates can temporarily withhold bone data. Rebuilds merge into the existing target cache and tolerate up to eight missed 16 ms snapshots before expiry; local/team filtering and root/mesh identity changes still remove a target immediately. Each target calibrates the stable actor-root offset from the skeletal mesh's live `ComponentToWorld` translation and uses the slower replicated root only as a fallback. Stable `GEngine -> GameViewport` state is memoized and per-player fields are gathered with scatter reads. In `--boxes` mode, only the current camera and cached world-space anchors are reprojected at 360 Hz; when skeletons are enabled, their bone traversal runs at the 16 ms actor refresh rate and their cached world points are projected at the display rate. When llama markers are enabled, cached actor positions update every 100 ms and a missing discovery retries after one second. When configured, `CurrentVehicle` and `CurrentWeapon` refresh independently every 100 ms. Held-weapon detection performs the direct `CurrentWeapon -> WeaponData -> ItemName` reads only at that rate. The active aim loop runs every 4 ms and reuses the latest actor, vehicle, and weapon state; when no aim key is held and boxes, skeletons, and llama markers are disabled, it performs no camera, visibility, or bone reads. A snapshot older than 100 ms is discarded and any active aim state is cleared rather than targeting stale objects.

Existing box targets retain their mesh-local anchor and latest fast-refresh position during the 16 ms eligibility rebuild. Only a newly observed or identity-changed target performs the one-time mesh-transform calibration, preventing the slower discovery snapshot from periodically resetting live motion.

When the item overlay is enabled, ground-loot actors refresh every two seconds; actor classification, item definitions, names, pickup-effect rarity values, and negative non-pickup results are cached. The validated target build 43.00 pickup classes filter unrelated actors before item fields are read. Class discovery is bounded to 2,048 actors per pass, and pickup field reads remain bounded to 32 candidates per pass. Known pickups are revalidated directly even when they temporarily leave the streamed actor list; a failed read retains the last valid marker for up to four seconds. Picked-up items are removed when their pickup flag confirms collection. Use `--read-only --item-probe` for five read-only tracking samples.

In a live 16-player read-only comparison, the original 1 ms full-scan loop averaged about 2.5% of one host CPU after attachment. The optimized idle loop averaged about 0.2% under the same bounded measurement. A cold protected-DTB recovery still performs the physical scan once, but a subsequent validated cache hit reduced a four-second launch sample from 23% average CPU to 1%.

The actor scan remains read-only. When `--exclude-isabot` is selected, player states marked by `APlayerState::bIsABot` are filtered before pawn resolution and do not enter the printed snapshot or targeting candidates. Aim candidates are also rejected unless `UWorld` time at `+0x7A8` minus mesh `LastRenderTimeOnScreen` at `+0x32C` is at most `0.06` seconds; this visibility filter affects targeting only and does not hide entries from the actor-position printout. Holding the configured aim key activates the targeting prototype, which acquires the nearest visible enemy within the configured aim cone and retains that pawn until the key is released. Aim FOV is the full cone width in degrees, from 1 through 360; the default 60-degree width preserves the former 30-degree half-angle. Set `--aim-fov DEGREES` or use Aim > Aim FOV. Aim > Show FOV circle, or `--fov-circle`, draws the acquisition boundary using the live camera projection; it is off by default. When the cone covers the entire visible screen, the outline is clipped to the screen corners. The default is right mouse button. In Aim > Aim key, click the row and press a keyboard key or mouse button; Esc cancels, and Right Shift remains reserved for the menu. The key is saved as `aim.key` in the menu settings file. Through the configured head range, bone resolution requests the verified profile's head (`68` on the active 135-bone rig, `66` on the alternate 133-bone rig); beyond it, it requests torso index `3`. Set `--headshot-range METERS` or use Aim > Head aim range in the menu; the default is `50`, valid values are `0` through `1000`, and `0` requests torso at every distance. Weapon tuning > Shotgun head aim, or `--shotgun-head-aim`, requests the head whenever the held weapon resolves as a shotgun, regardless of the general head range; it is off by default and independent of shotgun smoothing. The requested profile index is validated relative to the skeletal-mesh component rather than the pawn root; unknown rigs and unsupported leader-pose state fail closed instead of selecting a geometric substitute. Resolution prefers the array at `Mesh + 0x660` and falls back to `Mesh + 0x670`; failure skips the pawn rather than using its capsule. The target delta is calculated relative to the decoded camera, divided by the effective smoothing value, and written through `APlayerController::RotationInput`. A configured held-weapon override is selected first, then the vehicle value, then ordinary smoothing. `RotationInput` is cleared while idle, on shutdown, and when the controller changes. Every smoothing value must be at least `1`; ordinary smoothing defaults to `34`.

Enable **Visuals → Llama indicators** or pass `--llamas` to show a small piñata marker pointing to each projected loot llama. The indicator is off by default; `--no-llamas` disables it for a launch. The original marker artwork is in `assets/llama-marker.svg`, with an embedded palette generated by `tools/generate-llama-marker.py`. The live `AGameStateAthena::MapInfo` class reference identifies the llama actor class. Loaded actors of that class qualify when their `AAthenaSupplyDrop::SpawnOffsetZ` is finite and in the configured range and their root position is readable. Discovery refreshes every ten seconds, marker positions every 100 ms, and a temporary streaming gap can retain previously found actors for up to 30 seconds. The indicator never sends aim input; the old `U` llama targeting mode and llama smoothing setting have been removed. Run `--llama-probe --read-only` to inspect discovery without drawing an overlay.

Enable **Visuals → Ground loot** or pass `--items` to draw icons for ground pickups. When ground loot is on, **Include ammo**, **Minimum rarity**, and **Loot max distance** appear beneath it. Selecting a minimum rarity also reveals **Hide weapons at this rarity** directly below it. Loose ammunition is excluded by default and can also be enabled with `--item-ammo`. Minimum rarity starts at All; cycle it through Common, Uncommon, Rare, Epic, Legendary, Mythic, Transcendent, and Unattainable, or pass `--item-rarity LEVEL`. Pickups without a resolved rarity appear at All and are hidden when a minimum is selected. **Hide weapons at this rarity**, or `--item-exclude-selected-rarity-weapons`, excludes weapon definitions whose rarity exactly matches the selected minimum; higher rarity weapons and non-weapon items at the minimum remain visible. The option has no effect when the minimum is All. Weapon identity requires both the bundled target build 43.00 `FortWeaponItemDefinition` class hierarchy and a weapon `EFortItemType`; consumables that inherit weapon classes remain visible, and unresolved definitions remain visible. `--item-distance METERS` sets the maximum distance from the camera (default 75, valid 0 through 1000); the menu changes the same value. The distance limits which pickups appear, but individual item cards show only the icon and rarity background. The Aim and Weapons tabs show their dependent controls beneath **Aim assist**. **Mouse deg/count** appears only for Mouse output, and **Vehicle smoothing** appears only while Vehicle override is enabled. Each icon card uses the pickup-effect rarity read through `ParentPickupActor` and `PickupRarityLevel`. The offline icon catalog in `assets/item-icons` contains 781 named icons from the current game database's [weapons](https://fortnite.gs/weapons/), [items](https://fortnite.gs/items/), and [Battle Royale loot](https://fortnite.gs/loot/battle-royale/) listings. Run `python3 tools/update-item-icons.py` after a game update to refresh it; only the update needs Pillow and curl. An item without catalog art gets a rarity-colored card labeled with its initials rather than a question mark. Item icons stay at their projected pickup positions, including when pickups overlap. New pickups must first be instantiated in the client's loaded levels; known pickups can persist briefly through streaming or read gaps. This overlay sends no aim input.

Point the screen center at a visible ground-loot icon and press **O** to blacklist that item type. The icon closest to the crosshair within 36 pixels is selected; the selection uses the icon center and only considers icons the overlay actually drew. Every pickup with the same displayed item name is then hidden, including in later matches. The **Blacklist** menu tab shows saved entries ten per page; use Left/Right on its Page row to browse, and press Enter/Space or click **REMOVE** on an entry to show it again. Entries are stored as hex-encoded names in the existing mode-0600 menu settings file. O does nothing while the menu is open.

The **Keywords** tab accepts case-insensitive item-name substrings. Select **Add keyword**, type a word such as `super`, and press Enter; Escape cancels. Matching ground items ignore **Loot max distance** while their pickup actors remain in the client's loaded levels. The blacklist, ammo setting, and rarity filters still apply. **Keyword tracer lines** draws from screen center to a matching item's icon when it is in view, or to the screen edge in its direction when it is outside the camera view, including behind the camera. Remove a keyword from its paged list with Enter, Space, or **REMOVE**. Keywords and the tracer switch are saved with the other menu settings.

Enable **Visuals → Chest indicators** or pass `--chests` to mark unopened ordinary and rare chests in loaded levels with a small chest icon. **Chest max distance**, or `--chest-distance METERS`, limits them to 0 through 1000 m; the default is 100 m. Opening a chest removes it at the next 500 ms state check, and a full discovery pass runs every eight seconds to find newly streamed chests. The indicator decodes live 43.10 class names and checks their class-default-object relationship, so a different name-pool entry assignment after restarting the game does not invalidate the matcher. It recognizes `Tiered_Chest_Athena_C`, seasonal `Tiered_Chest_*_C` variants such as `Tiered_Chest_6_Figment_C`, `AlwaysSpawn_NormalChest_C`, and `AlwaysSpawn_RareChest_C`. Ammo boxes, produce boxes, and fishing barrels remain excluded. The client must have instantiated the chest actor; this does not locate buried Sprite Chests that are absent from loaded levels. `--read-only --chest-probe` reports class counts, searched counts, and projected markers without drawing an overlay.

Enable **Visuals → Vending machines** or pass `--vending-machines` to mark loaded vending actors. Its **Minimum rarity** and **Vending max distance** controls appear underneath; `--vending-rarity LEVEL` and `--vending-distance METERS` set the same values for one launch. Distance defaults to 150 m and accepts 0 through 1000 m. Discovery recognizes Phoenix and classic native vending actors, plus Blueprint descendants of `B_Athena_VendingMachine_C` under the verified item-collector class. For current Blueprint machines, the scanner reads each populated output item entry and its `FortItemComponentData_Rarity`, then marks the highest offered rarity as **BEST**. The minimum-rarity filter compares against that best offer. Stock may be empty until the machine initializes, so the marker shows **STOCK LOADING** until an offered rarity is available; these markers remain visible under a selected minimum. Phoenix machines still use `VendingTier` as a provisional rarity mapping, which needs an in-match comparison. Enable **Visuals → Closest vehicle** or pass `--closest-vehicle` to mark only the nearest unoccupied loaded `FortAthenaVehicle`; its distance is shown on the marker. Driver and passenger flags are refreshed every 100 ms, and an unreadable occupancy state is treated as occupied. Both features are off by default and scan loaded levels every two seconds. `--world-object-probe` performs a read-only class and actor scan without drawing an overlay. The item rarity component was verified from a live Figment vending offer; the final on-screen marker still needs a direct check.

The **Vehicles** tab groups known SDK vehicle families under recognizable names: Cars, Motorcycles, Motorboats, Helicopters, Planes & spacecraft, UFOs, Ballers, Hoverboards, Quadcrashers, Tanks, Turrets, and Other vehicles. Toggle **Closest vehicle** there or in Visuals, then choose which categories may become the nearest marker. All categories start enabled. Existing `visuals.vehicle_type.<type>` settings remain readable; when an older config disabled one family, its whole new category stays disabled. Classification walks each live actor's class ancestry, so Blueprint variants inherit their category. The read-only world-object probe prints the current class names and internal families; an unrecognized class uses **Other vehicles** until cataloged. Occupied vehicles remain excluded regardless of the whitelist.

`PlayerArray` contains global player-state records, but the client does not necessarily instantiate a pawn for every remote state. The terminal distinguishes raw states, filtered bots, human states, and positioned pawns. A live 100-player-match check found 121 raw states, 95 bots, 26 human states, and only 2-4 locally instantiated human pawns; all unresolved humans failed specifically at `PawnPrivate`. Scanning roughly 1,490 persistent-level actors recovered none of the missing states, confirming that distant non-relevant pawns were absent from client memory rather than skipped by traversal.

Use `--clear-aim` to zero pending controller rotation input and exit without running the targeting loop.

Use `--read-only` during update validation to print actors and the right-button state without writing any controller aim field.

Use `--bone-probe` for a one-shot, read-only comparison of the primary and cached pose arrays. Bone roles come from a verified reference-parent profile; sampled transforms alone do not establish a joint name.

The native Windows reader discovers `_EPROCESS::SectionBaseAddress` from the running kernel and uses it to obtain the ASLR image base before the physical DTB scan. The current Windows build 26200 PDB value `0x2B0` remains a fallback. That fallback reads only a bounded `0x400`-byte EPROCESS prefix. Process selection accepts Windows EPROCESS name truncation, validates each candidate's PE image and DTB, and excludes candidates with a different readable full name. If the game PEB is unreadable, only one candidate with a validated target world can be selected. If the section-base field moves again, the program scans the bounded `_EPROCESS` prefix for aligned user-image candidates and validates ambiguous candidates through recovered DTBs instead of immediately falling back to the preferred image base.

## UE5 values

The current PC offset header targets `++Fortnite+Release-43.11-CL-60803671-Windows`; the PS4 header targets `43.11-CL-60687381` and has a separate [PS4 evidence record](docs/ps4-port-status.md). The [43.10 test status](docs/target-43.10-test-status.md), 43.10 USMAP, 43.00 reflected SDK, and [42.40 status](docs/target-42.40-test-status.md) are historical references. The 43.10 USMAP is a serialization mapping, not a reflected C++ SDK.

The 43.00 reflected SDK passed coverage and layout validation. Its inherited in-process support code still has unavailable protected globals set to zero and opaque or negative-offset predefined container metadata. It is a historical reference for reflected types, members and USMAP data, not a fully compiled or verified 43.10 guest runtime SDK. Winshipping uses its own external reader and explicit offsets rather than those generated runtime helpers.

The table below is the historical 43.10 snapshot. Current values are in the [PC profile](src/platform/pc/Offsets.hpp) and [PS4 profile](src/platform/ps4/Offsets.hpp). A reflected member does not by itself validate its current gameplay behavior.

<!-- CURRENT-OFFSETS-BEGIN -->
| Value | Offset / mask |
|---|---:|
| `GEngine RVA` | `0x1C9DC1D8` |
| `UGameEngine::GameViewport` | `0xB70` |
| `UGameViewportClient::World` | `0x78` |
| `UWorld::GameState` | `0x1C0` |
| `UWorld::OwningGameInstance` | `0x238` |
| `World camera-location pointer` | `0x168` |
| `World encoded-rotation pointer` | `0x178` |
| `World time seconds (double)` | `0x7A8` |
| `Controller cached FOV factor` | `0x37C` |
| `UWorld::Levels` | `0x1D8` |
| `Encoded rotation A` | `0x0` |
| `Encoded rotation B` | `0x20` |
| `Encoded rotation C` | `0x1D0` |
| `AGameStateBase::PlayerArray` | `0x290` |
| `AGameStateAthena::MapInfo` | `0x2138` |
| `MapInfo llama class reference` | `0x3D8` |
| `UGameInstance::LocalPlayers` | `0x38` |
| `UPlayer::PlayerController` | `0x30` |
| `APlayerController::AcknowledgedPawn` | `0x320` |
| `APlayerController::PlayerCameraManager` | `0x330` |
| `AController::ControlRotation` | `0x2F0` |
| `APlayerController::NetConnection` | `0x4B0` |
| `Controller RotationInput (three doubles)` | `0x4B8` |
| `PlayerAimOffset` | `0x23A0` |
| `WeaponRecoilOffset` | `0x23B8` |
| `WeaponOffsetCorrection` | `0x23D0` |
| `APlayerCameraManager::DefaultFOV` | `0x28C` |
| `APlayerCameraManager::CameraCachePrivate` | `0x15A0` |
| `FCameraCacheEntry::POV` | `0x10` |
| `FMinimalViewInfo::Location` | `0x0` |
| `FMinimalViewInfo::Rotation` | `0x18` |
| `FMinimalViewInfo::FOV` | `0x30` |
| `APlayerState::PawnPrivate` | `0x2F0` |
| `bIsABot byte` | `0x282` |
| `bIsABot mask` | `0x08 (bit 3)` |
| `AFortPlayerStateAthena::TeamIndex` | `0xF81` |
| `AActor::RootComponent` | `0x1B0` |
| `AAthenaSupplyDrop::SpawnOffsetZ` | `0xA50` |
| `ULevel::Actors` | `0x1D8` |
| `Pickup bPickedUp byte` | `0x294` |
| `Pickup bPickedUp mask` | `0x04 (bit 2)` |
| `Pickup PrimaryPickupItemEntry` | `0x370` |
| `FItemEntry::ItemDefinition` | `0x10` |
| `ItemDefinition::ItemName` | `0x38` |
| `PickupEffect::ParentPickupActor` | `0x298` |
| `PickupsParent::PickupRarityLevel` | `0x384` |
| `FTextData fallback string pointer` | `0x20` |
| `FTextData fallback length` | `0x28` |
| `FTextData alternative string pointer` | `0x28` |
| `FTextData alternative length` | `0x30` |
| `Discovered UObject Class pointer` | `0x8` |
| `UObject encoded FName` | `0x18` |
| `UClass::ClassDefaultObject` | `0x110` |
| `ACharacter::Mesh` | `0x2F8` |
| `AFortPawn::bIsDBNO byte` | `0x892` |
| `AFortPawn::bIsDBNO mask` | `0x80 (bit 7)` |
| `AFortPawn::CurrentWeapon` | `0x9E0` |
| `AFortPlayerPawn::CurrentVehicle` | `0x2CE0` |
| `SkinnedMeshComponent::SkeletalMesh` | `0x5D8` |
| `SkinnedMeshComponent::SkinnedAsset` | `0x5E0` |
| `SkinnedMeshComponent::LeaderPoseComponent` | `0x5E8` |
| `SkeletalMesh raw reference-bone TArray` | `0x280` |
| `SkeletalMesh final reference-bone TArray` | `0x2A0` |
| `Mesh ComponentToWorld` | `0x1E0` |
| `Primary component-space pose TArray` | `0x660` |
| `Cached component-space pose TArray` | `0x670` |
| `APawn::PlayerState` | `0x298` |
| `USceneComponent::RelativeLocation` | `0x140` |
| `Mesh LastRenderTimeOnScreen (float)` | `0x32C` |
| `AFortWeapon::WeaponData` | `0x6D0` |
<!-- CURRENT-OFFSETS-END -->

`FVector` contains three doubles. The validated world path is `GEngine -> GameViewport -> World -> GameState -> PlayerArray`, with pawns reached through `PawnPrivate`; the obsolete direct-GWorld fallback remains removed. The live 43.10 offset probe followed this chain into the lobby and read one PlayerArray entry. The current lobby had no acknowledged pawn, so pawn-specific fields still need an in-match check.

Camera location and encoded rotation use `World+0x168/+0x178`, with rotation components at `0x0/0x20/0x1D0` decoded as `pitch = asin(c)` and `yaw = atan2(-a, b)`. Native code and retained live reads from 43.00 established the controller's cached FOV factor at `+0x37C` as `view FOV / max(CameraManager.DefaultFOV, 0.01)`. The fallback uses reflected `DefaultFOV+0x28C`. The 43.10 lobby probe read `DefaultFOV=90` and `CameraCachePrivate` FOV about 54 degrees.

The current World clock is a double at `+0x7A8`; repeated 43.10 live reads increased monotonically. The 43.10 native screen-state selector at RVA `0xC80B5` loads general render time from mesh `+0x328` or on-screen render time from `+0x32C`, both floats, and compares the result against the same World clock. Recent on-screen rendering remains a visibility heuristic, not an authoritative line-of-sight test.

Held-weapon classification now follows `Pawn+0x9E0 -> Weapon+0x6D0 -> ItemDefinition.ItemName+0x38`. The pickup, weapon-definition, vending, vehicle, and building-container class anchors were refreshed from the live 43.10 class scan and passed their read-only class checks. Current text decoding retains checked string/length candidates at `0x28/0x30` and `0x20/0x28`; the old loot session does not validate either layout for every 43.10 text object. Current in-match loot, held-weapon categories and vehicle behavior still need live coverage.

## Bone validation

A repeatable read-only name decoder identified all 135 unique bone names on the sampled mesh and validated every parent index. `SkeletalMesh+0x5E8` selected its raw-105/final-135 reference domain; `SkinnedAsset+0x5F0` pointed to a different raw-103/final-133 domain. Both raw lists exactly matched their final-list prefixes. All 501 re-read source links, headers and name/parent records were unchanged.

The active profile binds `Root=0`, `pelvis=2`, `spine_03=5`, `spine_05=7`, `neck_01=66`, `neck_02=67`, and `Head=68`. The alternate profile has `neck_01=64`, `neck_02=65`, and `Head=66`. Torso targeting remains `spine_01=3`. The old fixed index `110` is a virtual right-hand bone on the active rig and must not be treated as its head.

The resolver matches the independently verified parent prefix in the complete final reference-bone tree, checks the pose count and selected asset, and re-reads the final metadata for coherence. The raw header/count remains a consistency check; runtime resolution does not require the cold raw-reference payload to be resident. Session-specific encoded name IDs are not shipped. Unknown parent profiles and unsupported leader-pose state are rejected. Both pose arrays at `+0x660/+0x670` use 96-byte transforms; positions are combined with `ComponentToWorld+0x1E0`.

Semantic discovery and validation make future updates reviewable and reject unsupported layouts. They do not guarantee compatibility with every future game update, skeleton, protection change or paged-out field. Re-run discovery, output validation and native/live checks after an update before accepting new offsets.

## Regenerating the reference SDK

The canonical external dumper is `/home/andrew/programs/Dumper-7-VGK`. On this host, build it, install its checksum-pinned optional paging runtime, and generate from the running game with:

```sh
cd /home/andrew/programs/Dumper-7-VGK
cmake -S . -B build-native -DCMAKE_BUILD_TYPE=Release
cmake --build build-native -j4
python3 tools/install-paging-libraries.py
/bin/csu ./build-native/bin/dumper7-qemu --qemu win-gaming --process FortniteClient-Win64-Shipping.exe --output ./SDK
python3 tests/validate_fortnite_sdk.py SDK/43.00-CL-59596594-Fortnite
```

The installer verifies the official runtime archive and installs the managed libraries under `build-native/bin/paging`; the installed MemProcFS 5.19.0 runtime and its 11 file hashes were checked for this run. It can retrieve Windows symbols when needed. The dumper verifies read-only acquisition, the matching QEMU RAM source, process DTB and image before recovering paged metadata. Ordinary disk pagefile data is unavailable without its backing source. Use `--paging-libraries DIRECTORY` for another installation, or `--no-paging` only when resident metadata is sufficient. Failed recovery remains an error.

The version label is discovered from the current image; use the resulting directory name when validating a different build. An ambiguous label requires an explicit `--game-version`. Validate fresh output and review native fields before replacing the repository reference or deploying consumer offsets. This command does not enable the generated guest runtime helpers.

# PS4 headless call agent

The PS4 ShellUI overlay can control a separate game-side call agent for the Misc tab's cannon chest teleport option. Build and deployment details are in [docs/ps4-headless-agent.md](docs/ps4-headless-agent.md).
