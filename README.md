# winshipping

C++ UE5 actor-position monitor and targeting prototype for the `win-gaming` Windows VM. It reads QEMU guest RAM and Windows kernel/process memory through the same native memory implementation used by Vancar; it does not use memflow.

## Configure

The executable name is configured in `src/Config.hpp`:

```cpp
inline constexpr std::string_view TargetProcessName = "FortniteClient-Win64-Shipping.exe";
```

## Build

```sh
make
```

The build uses a C++17 compiler, C compiler, libvirt headers/library, and Linux VFIO headers. It builds the same retained display-plane backend and CPU rasterizer as Vancar. No memflow source, plugins, Cargo build, external BAR1 launcher, or separate overlay process is required.

The native QEMU attachment needs access to the VM process, its memory, and VFIO descriptors. Run with sufficient host privileges for those resources:

```sh
/bin/csu ./build/winshipping
```

The default launch is equivalent to `--smoothing 34 --ignore-isabot --boxes --weapon-smoothing sniper=1 --weapon-smoothing shotgun=9 --aim-mode memory`. `make test-retained test-native test-menu test-mouse` runs retained-plane, native-memory, menu, and mouse-motion tests without starting or changing the guest. Run `./build/winshipping --offset-probe` for a one-shot, read-only check of the saved world chain against the current guest process.

## Display menu

Right Shift opens or closes the Vancar-style display menu. Use the mouse or Tab/arrow keys to select a tab and setting; Left/Right changes a value and Enter toggles a switch. Its Aim, Weapons, Visuals, and Misc tabs control winshipping's right-mouse and `U`/`Y` targeting modes, memory versus mouse output, ordinary and vehicle smoothing, mouse degrees per count, all held-weapon smoothing overrides, boxes versus chams, bot/team filters, box colors, debug output, and actor-list length. The item-name filter is still supplied with `--item-name`; the menu can change its minimum rarity. Feature keys are suppressed while the menu is open.

On a multi-monitor guest, pass `--display-head N` to select NVIDIA display head `N` (0 through 7) when automatic selection targets another monitor. The backend checks that the requested head is active before changing the display plane. On the current `win-gaming` setup, the game monitor is head `0` with a `0xd1` main-plane format, so launch with `/bin/csu ./build/winshipping --display-head 0`. The compositor keeps its own A8R8G8B8 surface while accepting that main plane as a color-pipeline reference.

Menu changes take effect immediately and are saved in `$XDG_CONFIG_HOME/winshipping/config.ini`, or `~/.config/winshipping/config.ini` when XDG_CONFIG_HOME is unset. Saved values load on the next launch; explicit command-line values override them for that launch. `--no-menu` disables the display menu. `--read-only` disables the menu, boxes, chams, and targeting for a diagnostic run.

`--aim-mode mouse` sends relative events through the host evdev mouse that libvirt already passes to this VM. It applies to pawn, llama, and ground-item targeting, uses the same target selection and smoothing as memory mode, and does not write controller rotation while active. Winshipping finds the relative mouse from the live domain XML; use `--mouse-evdev PATH` if more than one is configured. It checks for QEMU's mouse grab before each write and refuses movement when the guest has released the mouse. Each movement is one kernel evdev write; no per-movement QMP request or shell command is used. `--mouse-degrees-per-count` adjusts the conversion from desired camera rotation to relative mouse counts (default `0.05`, range `0.001` through `0.2`). Tune it to the guest game's mouse sensitivity. For this VM, run `/bin/csu ./build/winshipping --display-head 0 --aim-mode mouse`.

For a manual mouse-motion sample on the current SINOWEALTH mouse, run `/bin/csu ./build/mouse-capture --device /dev/hidraw4 --output /tmp/winshipping-manual-mouse.csv --duration 120`. The tool checks the HID report descriptor before decoding, reads raw reports alongside QEMU's evdev grab, and creates a mode-0600 CSV containing only elapsed nanoseconds and relative X/Y counts. It does not record buttons, scroll events, or absolute positions, and it never sends mouse events. `/bin/csu` creates a root-owned file; use `/bin/csu chown "$USER:$USER" /tmp/winshipping-manual-mouse.csv` when the capture ends if you want to read it as your account. The `hidrawN` number can change after reconnecting the device; match its sysfs parent to the mouse evdev device before rerunning. The capture can measure manual timing and movement shape, but does not establish whether generated movement is accepted by any game or anti-cheat system.

With the game closed, `/bin/csu ./build/mouse-pattern-test --output /tmp/winshipping-mouse-pattern.csv` sends a bounded diagnostic movement pattern through the same `MouseMotion` and `EvdevMouse` code as mouse aim. It uses the normal smoothing value of 34, the default 0.05 degrees per count, and the overlay's nominal 2778-microsecond loop interval. It sends no clicks, stops if QEMU has not grabbed the mouse, returns zero net counts when possible, and saves a mode-0600 CSV of host send times and counts. The mouse moves for about six seconds; use a fresh output filename for each run and change ownership with `/bin/csu chown "$USER:$USER" FILE` after it finishes. This exercises the input path without running target selection or measuring the game's live workload.

`--no-pause` asks the retained-plane backend to keep the VM running through overlay setup, display transitions, and cleanup. It is a launch option and is not saved in the menu config.

Pass `--vehicle-smoothing FLOAT` to use a separate normal-aim smoothing value while the local pawn has a non-null `APlayerPawn::CurrentVehicle`. For example, `--smoothing 11 --vehicle-smoothing 5` uses `11` on foot and `5` as either a driver or passenger. The option is disabled when omitted, so it adds no vehicle-state reads to the normal polling path.

Pass repeatable `--weapon-smoothing TYPE=FLOAT` options to override normal-aim smoothing for the weapon currently held. For example, `--weapon-smoothing rifle=7 --weapon-smoothing shotgun=3 --weapon-smoothing sniper=12` leaves every unspecified weapon on the ordinary on-foot or vehicle value. Supported types are `pistol`, `shotgun`, `rifle`, `smg`, `sniper`, `launcher`, `bow`, `minigun`, `melee`, `utility`, `unarmed`, and `unknown`; `other` is accepted as an alias for `unknown`. If the same type appears more than once, the last value wins. A weapon override takes precedence over `--vehicle-smoothing` because it is more specific. Detection and its extra reads are disabled unless at least one weapon override is configured.

AI-controlled match participants are included in actor output, aim selection, chams, and boxes by default. Pass `--exclude-isabot` to filter every player state marked by `APlayerState::bIsABot`, including fully functional match bots rather than only creative-map dummy pawns.

Pass `--ignore-teams` to allow aim selection, chams, and boxes to consider pawns on the local team. The local pawn itself remains excluded. Team filtering remains enabled by default.

Pass `--chams` to apply the engine's pawn custom-depth highlight to eligible player pawns. It enables `UPawnComponent_CustomDepth`, sets all three affiliation slots to the original constant profile `12`, and forces that stencil and custom-depth bit onto the pawn's primary mesh. Chams do not use the render-timestamp visibility test, have no distance limit, and use the same bot and team filters as aim. Original component and mesh data is cached once and restored when a pawn leaves the eligible set or the program exits. `--read-only` suppresses all highlight writes.

Boxes are enabled by default and are a mutually exclusive alternative to `--chams`; pass `--no-boxes` to disable them. They project each eligible pawn through the live camera into the retained plane's current viewport. Visible targets are green and occluded targets are red by default according to the existing `LastRenderTime` predicate; both colors can be changed in the menu. The host creates a GPU-local display plane through the same in-process Vancar backend, verifies the NVIDIA RM free range before using it, paints through a sparse BAR1 mapping, and restores display state on shutdown. Setup, transitions, and cleanup may briefly pause the VM. The backend has a validated TU104 Turing profile and an experimental AD104 Ada profile; unsupported chipsets fail closed. There is no guest overlay process, injected module, graphics hook, or scanout backbuffer repaint loop.

Add `--debug` alongside `--boxes` for one-second actor/projection diagnostics and retained-frame counters. Box projection is capped at 360 Hz; the retained plane updates on submitted frames. It retries when the display state is temporarily unavailable and obtains the current resolution from the selected display head.

Player rectangles come from a stable world-space capsule centered on the actor
root rather than doubling the vertical screen-space difference between a head
bone and the root. Eight capsule-bound corners are projected, and only the
resulting width and height receive a short 20 ms smoothing filter. This avoids
the head/root projection collapsing under steep viewing angles while leaving
the current screen-space center responsive to camera motion. A plausible live
head bone is still required as an eligibility check so dormant replicated
player records without an instantiated renderable mesh do not receive boxes.

The five closest resolved pawns are printed by default, sorted by three-dimensional distance from the local pawn and excluding the local pawn itself. Pass `--print-actors` to expand the table to every resolved pawn.

## DTB handling

The native attachment finds the Windows kernel CR3 in guest low memory, validates `ntoskrnl.exe`, and enumerates processes and modules without memflow. For the protected target process it:

1. Masks non-address bits from the reported process DTB/CR3.
2. Requires the candidate DTB to translate the target image to an `MZ`/`PE` header and re-reads that header through the candidate process view.
3. Reuses `/tmp/winshipping-dtb-v1.cache` only when the process identity, image base, and reported DTB match and the candidate passes the same checks.
4. Scans guest-physical PML4 pages for PE-valid candidates if the reported and cached DTBs fail.

## Runtime performance

The monitor uses separate rates for input, world data, highlighting, vehicle state, weapon state, box projection, and terminal output. The idle loop polls one complete native Windows keyboard snapshot every 8 ms rather than issuing one guest read per key. Full PlayerArray/world discovery and box eligibility refresh every 16 ms, but the cached renderable targets' mesh transforms and visibility timestamps refresh in one lightweight scatter batch every 4 ms. Box eligibility uses the validated actor root and mesh identity rather than a skeletal head transform, because distant skeletal LOD updates can temporarily withhold bone data. Rebuilds merge into the existing target cache and tolerate up to eight missed 16 ms snapshots before expiry; local/team filtering and root/mesh identity changes still remove a target immediately. Each target calibrates the stable actor-root offset from the skeletal mesh's live `ComponentToWorld` translation and uses the slower replicated root only as a fallback. Stable `GEngine -> GameViewport` state is memoized and per-player fields are gathered with scatter reads. In `--boxes` mode, only the current camera and cached world-space anchors are reprojected at 360 Hz; bone traversal is kept out of that high-rate path. When configured, `CurrentVehicle` and `CurrentWeapon` refresh independently every 100 ms. Held-weapon detection performs the direct `CurrentWeapon -> WeaponData -> ItemName` reads only at that rate. The active aim loop runs every 4 ms and reuses the latest actor, vehicle, and weapon state; when no aim key is held and boxes are disabled, it performs no camera, visibility, or bone reads. A snapshot older than 100 ms is discarded and any active aim state is cleared rather than targeting stale objects.

Existing box targets retain their mesh-local anchor and latest fast-refresh position during the 16 ms eligibility rebuild. Only a newly observed or identity-changed target performs the one-time mesh-transform calibration, preventing the slower discovery snapshot from periodically resetting live motion.

Highlights are reconciled every 16 ms because the game can clear the primary mesh's custom-depth bit after it is written. Ground-loot actors refresh every two seconds; actor classification, successful and failed item definitions, normalized item names, pickup-effect rarity values, and negative non-pickup results are cached. Initial and expired ground-actor classification is limited to 32 actors per world refresh so thousands of unrelated virtual reads cannot form one guest-stalling burst. Newly loaded actors enter that bounded queue immediately, while negative entries are revalidated after 30 seconds and removed when their actor leaves the loaded levels. Rarity fields are added to the same small scatter batch only when `--rarity` is active.

In a live 16-player read-only comparison, the original 1 ms full-scan loop averaged about 2.5% of one host CPU after attachment. The optimized idle loop averaged about 0.2% under the same bounded measurement. A cold protected-DTB recovery still performs the physical scan once, but a subsequent validated cache hit reduced a four-second launch sample from 23% average CPU to 1%.

The actor scan remains read-only. When `--exclude-isabot` is selected, player states marked by `APlayerState::bIsABot` are filtered before pawn resolution and do not enter the printed snapshot or targeting candidates. Aim candidates are also rejected unless `UWorld::Seconds - USkinnedMeshComponent::LastRenderTime <= 0.06`; this visibility filter affects targeting only and does not hide entries from the actor-position printout. Holding the right mouse button (`VK_RBUTTON`) activates the targeting prototype, which acquires the nearest visible enemy within a 30-degree camera cone and retains that pawn until right-click is released. Through 50 meters, bone resolution requests head index `110`; beyond 50 meters it requests torso index `3`. The requested index is tried directly and validated relative to the skeletal-mesh component rather than the pawn root, with geometric scanning used only when that transform is unavailable. Resolution prefers the array at `Mesh + 0x660` and falls back to `Mesh + 0x670`; failure skips the pawn rather than using its capsule. The target delta is calculated relative to the decoded camera, divided by the effective smoothing value, and written through `APlayerController::RotationInput`. A configured held-weapon override is selected first, then the vehicle value, then ordinary smoothing. `RotationInput` is cleared while idle, on shutdown, and when the controller changes. Every smoothing value must be at least `1`; ordinary smoothing defaults to `34`.

Holding `U` (`VK_U`) activates llama targeting and takes priority over right-click targeting. The current build protects `AGameStateAthena::MapInfo`, so the old plain `MapInfo -> LlamaClass` pointer chain is no longer used. Instead, the loaded actor graph resolves each selector-dependent class slot through the shared live `UClass` metaclass and groups positioned actors by exact class. A class must have exactly three instances, be distributed across at least 100 meters, and pass a semantic `AAthenaSupplyDrop::SpawnOffsetZ` validation: every value must be finite and bounded, with at least one positive configured spawn offset. Discovery fails closed unless exactly one class qualifies. Successful discovery is cached for ten seconds and retained across temporary world-streaming gaps. The nearest cached llama is selected relative to the active camera and retained until `U` is released, which remains accurate while riding the battlebus. This route intentionally ignores mesh visibility and the normal camera-cone limit. Its smoothing is fixed at `1.0`, independent of `--smoothing`.

Pass `--item-name "NAME"` to enable ground-item targeting. The comparison is an ASCII case-insensitive substring, so `--item-name "stink rifle"` matches `Lawless Stink Rifle`. Add `--rarity RARITY` to set the minimum, case-insensitive rarity; accepted values are `Common`, `Uncommon`, `Rare`, `Epic`, `Legendary`, `Mythic`, `Transcendent`, and `Unattainable`. For example, `--item-name "shotgun" --rarity rare` includes rare, epic, legendary, mythic, transcendent, and unattainable shotguns while excluding common and uncommon ones. Rarity is resolved through the pickup effect's parent link and `APickupsParent::PickupRarityLevel`, rather than guessing from the item name or color. Loaded level actors are refreshed every two seconds, pickup metadata is cached, and the terminal reports the active name/minimum-rarity filter and current match count. Holding `Y` (`VK_Y`) selects the matching pickup nearest to the active camera and retains that actor until `Y` is released. This mode takes priority over llama and right-click targeting, ignores visibility and the normal camera-cone limit, and uses fixed smoothing `1.0`. Only pickup actors and effects replicated into the client's loaded levels can be found.

`PlayerArray` contains global player-state records, but the client does not necessarily instantiate a pawn for every remote state. The terminal distinguishes raw states, filtered bots, human states, and positioned pawns. A live 100-player-match check found 121 raw states, 95 bots, 26 human states, and only 2-4 locally instantiated human pawns; all unresolved humans failed specifically at `PawnPrivate`. Scanning roughly 1,490 persistent-level actors recovered none of the missing states, confirming that distant non-relevant pawns were absent from client memory rather than skipped by traversal.

Use `--clear-aim` to zero pending controller rotation input and exit without running the targeting loop.

Use `--read-only` during update validation to print actors, ground-item match counts, and the right-button, `U`, and `Y` states without writing any controller aim field.

Use `--bone-probe` for a one-shot, read-only comparison of the supplied primary and fallback bone-array pointers. Sample indices are treated only as structural probes and are not sourced from the potentially stale SDK.

The native Windows reader discovers `_EPROCESS::SectionBaseAddress` from the running kernel and uses it to obtain the ASLR image base before the physical DTB scan. The current Windows build 26200 PDB value `0x2B0` remains a fallback. That fallback reads only a bounded `0x400`-byte EPROCESS prefix. Process selection accepts Windows EPROCESS name truncation. If several processes share that prefix, each candidate must pass PE/DTB validation and the game-world pointer chain; selection fails closed unless exactly one does. If the section-base field moves again, the program scans the bounded `_EPROCESS` prefix for aligned user-image candidates and validates ambiguous candidates through recovered DTBs instead of immediately falling back to the preferred image base.

## UE5 values

The running Fortnite 42.40 build now passes the read-only world/PlayerArray
probe and a bounded actor-position pass. The reflected fields below were checked
against the local external Dumper-7 output for
`++Fortnite+Release-42.40-CL-59343437-Windows`. See [the test status](docs/fortnite-42.40-test-status.md)
for live evidence and remaining checks. Values marked `unverified carry-forward`
are not established by the current reflected dump or live checks.

| Value | Offset |
|---|---:|
| `GEngine` | `0x1B098778` (live validated and referenced by code) |
| `UGameEngine::GameViewport` | `0xB70` |
| `UGameViewportClient::World` | `0x78` |
| `UWorld::GameState` | `0x1D0` |
| `UWorld::OwningGameInstance` | `0x248` |
| world camera-location pointer | `0x178` (live validated) |
| world encoded-camera-rotation pointer | `0x188` (live validated) |
| `UWorld::Seconds` | `0x198` (live validated) |
| `UWorld::Levels` | `0x1E8` |
| `AGameStateBase::PlayerArray` | `0x288` |
| `UGameInstance::LocalPlayers` | `0x38` |
| `UPlayer::PlayerController` | `0x30` |
| `APlayerController::AcknowledgedPawn` | `0x318` |
| `APlayerController::PlayerCameraManager` | `0x328` |
| controller FOV scale (`horizontal FOV = scale * 90`) | `0x374` (unverified carry-forward) |
| `AController::ControlRotation` | `0x2E8` |
| `APlayerController::NetConnection` | `0x4A8` |
| `APlayerController::RotationInput` | `0x4B0` (unverified carry-forward) |
| `APlayerController::PlayerAimOffset` | `0x2310` |
| `APlayerController::WeaponRecoilOffset` | `0x2328` |
| `APlayerController::WeaponOffsetCorrection` | `0x2340` |
| `APlayerCameraManager::CameraCachePrivate` | `0x1590` |
| `APlayerState::PawnPrivate` | `0x2E8` |
| `APlayerState::bIsABot` | `0x27A`, bit 3 |
| `APlayerStateAthena::TeamIndex` | `0xF69` |
| `AActor::RootComponent` | `0x1B0` |
| live protected `UObject` slot storage | `0x20`, four low lanes at stride `0x20` (unverified carry-forward) |
| `ULevel::Actors` | `0x38` (unverified carry-forward) |
| `APickup::bPickedUp` | `0x28C`, bit 2 |
| `APickup::PrimaryPickupItemEntry` | `0x368` |
| `FItemEntry::ItemDefinition` | `0x10` |
| `UItemDefinitionBase::ItemName` | `0x38` |
| `APickupEffect::ParentPickupActor` | `0x290` |
| `APickupsParent::PickupRarityLevel` | `0x37C` |
| `AFortPawn::CurrentWeapon` | `0x9D0` |
| `AFortPlayerPawn::CurrentVehicle` | `0x2C60` |
| `AFortWeapon::WeaponData` | `0x648` |
| SDK `FTextData` string pointer / length | `0x28` / `0x30` (unverified carry-forward) |
| legacy live `FTextData` fallback pointer / length | `0x20` / `0x28` (unverified carry-forward) |
| `APlayerPawn::Mesh` | `0x2F0` |
| `AFortPlayerPawnAthena::CustomDepthComponent` | `0x4C38` |
| `UPawnComponent_CustomDepth::bEnableRenderCustomDepth` | `0xD0`, bit 0 |
| `UPawnComponent_CustomDepth::DefaultHighlightingData` | `0xF0` |
| `UPrimitiveComponent::bRenderCustomDepth` | `0x295`, bit 2 |
| `UPrimitiveComponent::CustomDepthStencilValue` | `0x2A8` |
| mesh `ComponentToWorld` | `0x1E0` (unverified carry-forward) |
| primary bone-array pointer | `0x660` (unverified carry-forward) |
| cached bone-array pointer | `0x670` (unverified carry-forward) |
| `USceneComponent::RelativeLocation` | `0x140` |
| mesh `LastRenderTimeOnScreen` | `0x54C` (live validated) |

`FVector` is three 64-bit floating-point values in this SDK. The viewport is resolved once through `GEngine -> GameViewport`; each refresh reads its current `World`, then follows `GameState -> PlayerArray -> PawnPrivate -> RootComponent -> RelativeLocation`. The obsolete direct-GWorld fallback was deliberately removed because its old RVA can resolve unrelated memory after an update. The terminal is rewritten with the available pawn positions.

The preferred live camera path uses the pointers at `UWorld + 0x178` and `UWorld + 0x188` for location and encoded rotation. Encoded rotation values are read at `0x0`, `0x20`, and `0x1D0`, then decoded with `pitch = asin(c)` and `yaw = atan2(-a, b)`. The ordinary camera-cache/controller fields remain unverified fallbacks.

A read-only ground-loot pass decoded 95 pickups through `APickup -> PrimaryPickupItemEntry -> ItemDefinition -> ItemName`, including an exact `Lawless Stink Rifle` actor and position. A second live pass correlated pickup-effect actors through `ParentPickupActor` and validated rarity values `0` through `3` against common ammo, uncommon, rare, and epic weapons. The current SDK places the final `FTextData` string pointer and length at `0x28/0x30`; the decoder tries that layout first and retains the previously live-validated `0x20/0x28` layout as a checked fallback for carried-over objects.

Held-weapon classification follows `APawn + 0x9A0 -> AWeapon + 0x608 -> UItemDefinitionBase::ItemName`. The readable item name is grouped into pistol, shotgun, rifle, SMG, sniper, launcher, bow, minigun, melee, or unknown categories. Although the SDK also defines a semantic `EWeaponType`, no current weapon or weapon-definition member stores that enum directly, so the program does not guess a nonexistent field offset.

The current custom-depth pointer was recovered from the supplied `ReviveFromDBNOTime` anchor. That field moved from `0x4988` to `0x4A78` (`+0xF0`); preserving the reflected `+0x80` spacing to `CustomDepthComponent` predicts `0x4AF8`. A read-only live pass then confirmed `Pawn + 0x4AF8` across 117 instantiated pawns: every pointer had the same component class, and the highlighting payload and matched-component array remained valid at component offsets `0xF0` and `0xF8`. The component's old plain `Outer == pawn` invariant no longer holds in this protected layout, so runtime validation now checks component class consistency instead. A live match exposed that the component enable flag is normally clear and that changing only `DefaultHighlightingData` no longer propagates profile 12 to the mesh. The working path now also forces `bEnableRenderCustomDepth`, the primary mesh stencil, and the mesh custom-depth bit; the latter is refreshed because the game may clear it during normal mesh updates.

## Bone validation

The bone resolver intentionally does not consume generated SDK class metadata. The supplied current offsets place the pose arrays at `Mesh + 0x660` and `Mesh + 0x670`. Each entry is expected to remain a `0x60`-byte `FTransform`, with `Mesh + 0x1E0` providing `ComponentToWorld`; live validation is still required before treating the carried-forward transform layout and bone indices as confirmed for this build. Resolution prefers `0x660` and uses `0x670` only as a fallback.

The probe also established geometric landmarks without assigning SDK names: index `0` was approximately 75 units below the capsule origin, index `3` approximately 20-25 units above it, and index `110` tracked the anatomical head across the sampled pawns. Runtime poses can move the mesh substantially away from the capsule origin, so head validation is anchored to `ComponentToWorld` and does not require the head to remain above the pawn root.
