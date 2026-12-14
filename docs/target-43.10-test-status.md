# Target 43.10 offset status

The live process in `win-gaming` reports `++Fortnite+Release-43.10-CL-60118918-Windows`. This update targets that exact build. The bundled 43.00 SDK remains a historical reference; it is not labeled as a 43.10 dump.

## Recovery and sources

- The QEMU external Dumper-7 fork attached read-only to the current process and decoded its 43.10 name pool. It could not validate the current `GUObjectArray`: no candidate table yielded three valid object chunks, so a complete new reflected SDK was not generated. The temporary Dumper-7 instrumentation and memory image remain outside this repository under `/tmp`.
- The live name decoder identified current static `UClass` RVAs by decoding class names in the unpacked image. Each Winshipping class consumer still verifies class relationships or its CDO before use.
- [FortForge's 43.10 mapping](https://www.fortforge.co.uk/mappings) confirms the build and was downloaded for comparison (SHA-256 `092a37e063382fc0001ca69e3d7374c5840f847dd038034681ff104b9552272a`). Its `.usmap` serialization indices do not directly provide native byte offsets.
- The [public 43.10 reflected-offset listing](https://www.cheatoffsets.com/g/fortnite) supplied the updated weapon, aim, mesh, and custom-depth member offsets. Those fields are source-derived until an in-match live check establishes their behavior.

## Live results

The read-only `--offset-probe` resolved `GEngine` RVA `0x1C9DC1D8`, GameViewport, World, GameState, a one-entry PlayerArray, GameInstance, LocalPlayer, and LocalController. It read a plausible camera location and rotation pointer, increasing World seconds, seven levels, 217 actors in the first level, a camera manager, `DefaultFOV=90`, and `CameraCache.FOV` around 54. The first level's `OwningWorld` pointed back to the same World. A PlayerState's class at `UObject+0x8` and CDO at `UClass+0x110` pointed back to the same class. The 43.00 `ULevel::Actors+0x208` decoded as an invalid array; 43.10 `+0x1D8` decoded as 217 actors with capacity 306.

The read-only `--world-object-probe` verified the three 43.10 vending and vehicle class anchors and enumerated 379 lobby actors. `--chest-probe --read-only --no-pause` verified the building-container class anchor and enumerated the same actors. `--item-probe --read-only --no-pause` verified pickup and weapon-definition class anchors over five samples. No vending actors, vehicles, pickups, buried containers, or player pawn were present in the lobby; these probes do not establish in-match rendering, aim, or the optional sand-spawner marker. Legacy player highlighting has since been removed from the runtime.

An in-match read-only visibility probe later found 32 PlayerArray entries and sampled valid pawn meshes. The old `Mesh+0x2EC` render field was zero; `Mesh+0x32C` was `184.629` while `World+0x7A8` was `184.633`, an age of about four milliseconds. After rebuilding, a second probe found two meshes with nearly zero age and one with an age of 433 ms, so the corrected field distinguishes recently rendered and stale meshes. The unpacked 43.10 native screen-state selector at RVA `0xC80E1` reads the on-screen timestamp at mesh `+0x32C` and compares it with the same World clock. Winshipping now uses that offset for boxes, skeleton colors, and aim visibility. The updated overlay started in the same match, reported an active box and acquired a visible enemy through the shared visibility predicate, then stopped cleanly and removed its retained display plane. The user-visible box color has not been independently checked.

The llama probe in a later match found that `AGameStateAthena::MapInfo` had moved from `GameState+0x2128` to `+0x2138`; the old field returned null. The new pointer exposed a `LlamaClass` whose CDO validated against its class. Across 108 streamed levels and 5,301 unique actors, the probe found four actors of that class, each with `SpawnOffsetZ=87` and a readable root position. All four passed the existing filter, and one projected on screen at 1920×1080. This validates discovery and projection in a live match; the visual marker still needs a direct display check.

| Native class | 43.10 RVA |
|---|---:|
| `BuildingContainer` | `0x19686340` |
| `BuildingItemCollectorActor` | `0x196A4EC0` |
| `BuildingPhoenixItemCollectorActor` | `0x196AA5A0` |
| `BuildingProp_VendingMachine` | `0x196BFC70` |
| `BuildingProp` | `0x196D06D0` |
| `FortPickup` | `0x19C71330` |
| `FortPickupEffect` | `0x19C71670` |
| `FortWorldItemDefinition` | `0x19C7C460` |
| `FortPhysicsPawn` | `0x19E377F0` |
| `FortWeaponItemDefinition` | `0x1A0EB850` |
| `FortAthenaVehicle` | `0x1A17C9E0` |

The 43.00 encoded name for `B_Athena_BuriedChest_Sand_Spawner_C` did not transfer to 43.10, and the old scanner disabled possible-site discovery. A read-only 43.10 match scan resolved that class through the live name pool, verified its class default object, and found four actors with finite positions. One possible site matched the X/Y location of a separately observed buried chest actor. The scan took 2.8 ms; a later sample projected two markers and generated ten drawing commands. The updated overlay attached to the current guest with the saved debug option enabled, and the user confirmed the amber markers appeared on the monitor. These are possible sites; the observation does not establish whether a particular site contains a Sprite Chest.

## In-match chest indicator probe

During an active match, the read-only `--chest-probe --no-pause --chest-distance 100` verified `ABuildingContainer` at RVA `0x19686340` and enumerated 108 loaded levels, 8,980 actors, and 253 container actors. Current-build name decoding identified `Tiered_Chest_Athena_C` (61, 18 with the searched bit), `AlwaysSpawn_NormalChest_C` (53, 6 searched), `AlwaysSpawn_RareChest_C` (4, 1 searched), `Tiered_Ammo_Athena_C` (113), `FoodBox_Produce_Athena_C` (18), and `Barrel_FishingRod_Container_Athena_C` (4). The marker filter retained 93 unsearched chest actors and excluded the ammo, produce, and fishing classes. It projected one chest marker within 100 m at 1920×1080 and generated eight draw commands. A second probe at 1000 m found 82 unsearched chests and projected four; the complete read-only process attachment and scan took 0.08 seconds. A later 6,939-actor scan measured 1,681 microseconds for discovery itself. The searched bit sample was taken after the user opened an ordinary chest; the changing streamed actor population means this is aggregate evidence, not a same-actor before/after trace. Actual appearance on the user's monitor remains unverified.

A later game launch exposed why the indicator went empty. The three chest class IDs changed from `0x78BF856B`, `0xCB48CF6A`, and `0x8EB2996B` to `0x49C1856B`, `0xF54ACF6A`, and `0xF0B3996B`, respectively. Their lower 16-bit entry offsets stayed `0x856B`, `0xCF6A`, and `0x996B`. The old full-ID matcher saw 151 containers but returned zero chests. After matching those entry offsets and checking each candidate class's default object, a read-only active-match probe found 60 unsearched chest actors and projected 15 within 1000 m, and then projected seven within the default 100 m range. Ammo, produce, and fishing container offsets remained distinct. This validates discovery and projection in the new session; the user's monitor display still needs visual confirmation.

A six-second chest-only overlay run in that match tracked 51 chests and submitted 7–10 projected markers within 100 m. It exited on SIGINT and removed its retained display plane. This checks runtime submission and cleanup, but the monitor appearance still needs a visual check.

After another game restart, both the FName block and entry offsets changed. The old lower-offset matcher saw 105 container actors and returned zero chests. The external read-only Dumper-7 name parser decoded the current classes as `Tiered_Ammo_Figment_C` and `Tiered_Chest_6_Figment_C`. Winshipping now reads the 43.10 name pool itself, validates `None` and the native `BuildingContainer` class, and classifies decoded names. The new read-only probe found 50 unopened chests and projected 15 within 1000 m, generating 120 draw commands. The name parser is specific to 43.10 CL-60118918 and must be revalidated after a game update.

The world-object scanner validates Phoenix and classic native vending class anchors and recognizes `B_Athena_VendingMachine_Figment_C` through `B_Athena_VendingMachine_C` → native `BuildingItemCollectorActor`. The Phoenix `VendingTier` offset does not apply to the Blueprint machine. In the live Figment match, each Blueprint machine had three collector units whose output entries were initially empty. Once stock initialized, `FCollectorUnitInfo::OutputItemEntry` contained the offered item definitions. Their `UItemDefinitionBase::DataList` contained `FortItemComponentData_Rarity`; a read-only sample resolved three current weapon offers as rarity value 4 (Legendary) and their ammo as value 0 (Common). The scanner now reports the highest offered rarity, so the card reads **BEST: LEGENDARY** for that machine. Another streamed machine with empty output slots remained unresolved and reads **STOCK LOADING**. Unknown stock stays visible under the selected minimum; known stock below the minimum is filtered. This is an offer-based result, not a verified independent machine-tier field.

The final rebuilt overlay was started with `--no-pause --display-head 0`, loaded `/home/andrew/.config/winshipping/config.ini`, attached to the current target PID 2412, and activated the retained 1920×1080 display plane. The user confirmed the in-match card displayed **BEST: LEGENDARY** beside the machine. The saved vending settings remained enabled, with minimum Epic and a 515 m maximum distance.
