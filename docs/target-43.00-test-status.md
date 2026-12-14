# Target 43.00 offset and SDK test status

Observed on November 2, 2026 against `win-gaming`, process
`FortniteClient-Win64-Shipping.exe`, build
`++Fortnite+Release-43.00-CL-59596594-Windows`.
The recorded process was PID 12424 with image base `0x7FF722120000`;
addresses below are evidence from that instance, not reusable process IDs or
absolute-address constants.

## Reflected SDK and provenance

The canonical external dumper generated the complete reflected output in
`/home/andrew/programs/Dumper-7-VGK/SDK/43.00-CL-59596594-Fortnite`.
The repository reference is
[sdk/43.00-CL-59596594-Fortnite](../sdk/43.00-CL-59596594-Fortnite),
with the validation report, generator/validator provenance and per-file SHA256
manifest in [VALIDATION.json](../sdk/43.00-CL-59596594-Fortnite/VALIDATION.json).
All 9,667 generated files, totaling 425,829,181 bytes, matched the canonical
source checksums. The old 42.40 copy was checksum-verified into a host-local
backup before replacement; its [test status](target-42.40-test-status.md)
remains historical evidence.

The retained [SDK validator report](target-43.00-evidence/sdk-validation.json)
reported no issues and 100% coverage for all four
categories: 24,490 reflected classes, 21,774 script structs, 89,075 expected
functions and 56,966 expected parameter structs. Generation also produced the
object/property dumps and USMAP. Eight explicitly `Unknown` USMAP property
descriptors remain warnings; two unresolved transient-name records refer to
one temporary UI `Border` object. These warnings remain explicit limitations rather than claims of complete
property-kind or transient-name recovery.

Before generation, live core validation checked `Guid` size/alignment `16/4`,
`Color` `4/4`, and double-based `Vector` `24/8`, with member offsets, element
sizes and array dimensions. It checked fixed arrays of lengths 3, 4 and 8,
class member extents, enum values, executable native entries, and complete
ordinary function lists across two independent owner classes. The 285 and 76
ordinary-function chains were complete; three separately classified delegate
signatures remained available to delegate properties.

The canonical dumper's 12 CTest targets passed again in the final completion
run, with zero failures. This includes discovery,
protected field decoding, target-reader, read-only Windows paging and level
actor discovery fixtures. A live read-only paging proof recovered a previously
unreadable metadata page through the verified RAM source while its guest PTE
remained unchanged. The final SDK generation completed with paging enabled;
metadata was not skipped or filled with guessed constants to complete it.

These checks establish reflected-output validity, not a compile-clean or
usable in-process SDK runtime. Generated `Basic.hpp` still sets protected
`GObjects`, name helpers and `ProcessEvent` globals to zero, and predefined
container metadata includes unavailable negative-offset or opaque layouts.
The support code is inherited from an in-process generator. Neither a complete
SDK compilation nor guest runtime use of those helpers is claimed. Winshipping
uses its own external reader and reviewed offsets instead.

## Current reflected offsets

The complete current table is in the [README](../README.md#ue5-values), generated
from [src/Offsets.hpp](../src/Offsets.hpp) during this refresh. Examples include
`PlayerArray+0x290`, `PawnPrivate+0x2F0`, `AcknowledgedPawn+0x320`,
`TeamIndex+0xF81`, `CurrentWeapon+0x9E0`, `WeaponData+0x650`,
`CurrentVehicle+0x2CE0`, and `CustomDepthComponent+0x4EA8`.
`bIsDBNO` is byte `0x892`, bit 7; mesh `bRenderCustomDepth` is byte `0x295`,
bit 3 (`0x08`).

Reflected `FCustomHighlighting` is five bytes. Its fifth byte is the team-display
override; an eight-byte legacy payload would overwrite adjacent bytes.
The refreshed reader/writer must respect this layout. Player highlighting writes,
held-weapon classification, vehicles, pickup categories and rarity behavior
have not been accepted through an in-match test by this update.

## Native world, camera and input evidence

The read-only offset probe succeeded through
`GEngine RVA 0x1C8E2F48 -> GameViewport+0xB70 -> World+0x78 -> GameState+0x1D0
-> PlayerArray+0x290`, yielding one lobby entry. The global was supported by
captured native references and checked object/pointer chains rather than an
old direct-GWorld address. The discovered `ULevel::Actors` offset is `0x208`;
the canonical generation required complete indexed actor ownership/coverage
and consistent candidates from seven independent levels.

The retained [camera/FOV evidence](target-43.00-evidence/camera-fov.json)
records World camera pointers at `+0x178/+0x188`, with encoded rotation values
at `0x0/0x20/0x1D0`. Retained live World and camera-manager samples agreed on
position `(80, 125952, 89.249969)` and approximately `0.870931` degrees pitch,
`-93` degrees yaw. Those samples were about 597 seconds apart, so this is
retained-sample agreement, not a simultaneous camera trace. The three-value
World decoder supplies zero roll; the cache retained a small nonzero roll.

Two independent captured native store sites establish the controller's cached
FOV factor at `+0x37C` as `view FOV / max(DefaultFOV, 0.01)`.
The reflected `DefaultFOV` is at manager `+0x28C`; the current
`CameraCachePrivate+0x15A0`, POV `+0x10`, has FOV at POV `+0x30`.
Live values were default 90, factor `0.5777778029441833`, and actual cached FOV
52 degrees. The fallback uses the measured default rather than always
multiplying by 90.

The retained [native instruction evidence](target-43.00-evidence/native-offsets.md)
establishes World seconds as a double at `+0x7B8`.
Independent [screen-state selector branches](target-43.00-evidence/render-timestamps.json)
establish general mesh render time
at `+0x2E8` and on-screen render time at `+0x2EC`, both floats. They choose the
latter using reflected `bUseScreenRenderStateForUpdate`, independently proving
the lane names even when both live timestamps are equal. The consumer uses
on-screen recency as a visibility heuristic; it does not prove line of sight.

Captured native pitch/yaw implementations accumulate doubles at controller
`+0x4B8/+0x4C0`, with a 24-byte accumulator copied by the derived input path.
This establishes the current `RotationInput` base `0x4B8` independently of
field spacing. The old `0x4B0` is now the reflected `NetConnection` pointer.
No in-match aim writes or input acceptance are established by these native
instruction checks.

Text decoding retains checked pointer/length candidates at `0x28/0x30` and
`0x20/0x28`. The old 42.40 pickup session does not establish the current layout
of every 43.00 text object; invalid text reads must fail rather than becoming
an item name.

## Reference-bone proof

The sampled mesh was `0x7FF164464D20`. Its reflected `SkeletalMesh+0x5E8`
selected asset `0x7FEE655ED800`, with 105 raw and 135 final reference bones,
matching the live 135-transform arrays at mesh `+0x660/+0x670`.
Its `SkinnedAsset+0x5F0` instead selected `0x7FEE64261000`, a different mesh
with 103 raw and 133 final bones. These pointers and their indices cannot be
interchanged. The common skeleton asset's larger global index domain is not
the mesh pose domain.

The retained [named reference-bone maps](target-43.00-evidence/reference-bones.json)
record all 135 unique names decoded by the focused read-only diagnostic.
Every complete name/parent tree passed; both raw lists exactly matched their
final-list prefixes. Re-reading 501 source-link, header and name/parent words
found no changes. `FName` is four bytes for this build, so the verified native
reference record is eight bytes: encoded name and signed parent index.
Session-specific encoded name IDs are not shipped in the consumer.

| Role | Active 105/135 mesh | Alternate 103/133 mesh |
|---|---:|---:|
| Root | 0 | 0 |
| pelvis | 2 | 2 |
| spine_01 (torso target) | 3 | 3 |
| spine_03 | 5 | 5 |
| spine_05 | 7 | 7 |
| neck_01 | 66 | 64 |
| neck_02 | 67 | 65 |
| Head | 68 | 66 |
| upperarm / lowerarm / hand L | 9 / 10 / 11 | 9 / 10 / 11 |
| upperarm / lowerarm / hand R | 38 / 39 / 40 | 37 / 38 / 39 |
| thigh / calf / foot L | 71 / 72 / 75 | 69 / 70 / 73 |
| thigh / calf / foot R | 78 / 79 / 82 | 76 / 77 / 80 |

The active mesh adds `upperarm_twist_02_l` at index 36 and
`upperarm_twist_02_r` at 65, shifting later indices. Old head index 110 is
explicitly `VB VB VB spine_05_upperarm_r_lowerarm_r_hand_r` on the active rig;
its sampled position matched the right hand, explaining the rejected skeleton.
The verified head is raw bone 68, not a virtual bone.

The parent-profile resolver binds these two independently verified layouts,
validates the complete final reference-bone tree and its known parent prefix,
matches the selected pose count, and re-reads source metadata. Unknown parent
profiles, inconsistent reads and unsupported leader-pose state fail closed. The observed mesh's
LeaderPoseComponent was null. The runtime checks raw header/count consistency
but does not depend on reading the raw-reference payload: the native reader
encountered a cold raw table after the dumper proof, while the final table
remained readable. The final table supplies the actual pose indices; missing
final metadata still fails closed. A leader or remapped pose needs its own
proven index-domain mapping; bone count alone is not a universal rig identity.

## Consumer validation and remaining acceptance

The [consumer build](target-43.00-evidence/consumer-build.log) passed.
The [consumer suites](target-43.00-evidence/consumer-tests.log) passed native
memory, menu, aim policy, item overlay, retained-plane host, mouse input and HID
checks before the final resident-table adaptation. After that change, the
[bone and aim rerun](target-43.00-evidence/bone-tests.log) passed all 12 bone
fixture groups and the aim-policy checks. The
[dumper suite](target-43.00-evidence/dumper-tests.log) independently passed
12 CTest targets.

The final [read-only lobby geometry probe](target-43.00-evidence/live-geometry.log)
returned success: two pose arrays, one target, one resolved skeleton, 15
projected skeleton links, one projected box and a valid 52-degree camera.
Head 68 produced plausible world coordinates in both 135-transform arrays.
The raw reference payload was unreadable by the native consumer, while the
complete final reference payload and its rechecks succeeded.

The lobby PlayerState's `PawnPrivate` was null. The temporary
[host-side probe](target-43.00-evidence/live-geometry-probe.cpp) inserted an
independently identified real lobby pawn into its host-only snapshot to
exercise the existing projection functions with actual mesh, root, world and
bone data. It did not create or modify a guest pawn, write guest memory, or
establish in-match PlayerArray-to-pawn resolution. The
[ordinary offset probe](target-43.00-evidence/offset-probe.log) separately
validated the world chain and one-entry lobby PlayerArray.

No current in-match aim/input test, player highlighting write test, person-confirmed overlay
alignment, or longer multiplayer-session acceptance is claimed. SDK validation,
native instruction evidence, CPU fixtures and a bounded read-only lobby probe
are separate proof levels.

Future updates still require fresh discovery and validation. Semantic
recognition and fail-closed gates help identify unsupported changes; they do
not guarantee that every future protection, metadata layout, skeleton or
paged-out field can be recovered.

## Session artifacts

The repository's [evidence directory](target-43.00-evidence) retains the reports
linked above. The following additional session traces are host-local paths,
not required runtime files:

- `/tmp/dumper-canonical-generation-final.log`
- `/tmp/dumper-canonical-validation-final.json`
- `/tmp/dumper-canonical-tests-completion.log`
- `/home/andrew/programs/Dumper-7-VGK/build-native/Testing/Temporary/LastTest.log`
- `/tmp/winshipping43-offset-probe.log`
- `/tmp/winshipping43-fov-proof.md` and `.json`
- `/tmp/winshipping43-render-timestamp-code-proof.md` and `.json`
- `/tmp/winshipping43-reference-bone-proof.md` and `.json`
- `/tmp/winshipping43-reference-bones-135.tsv` and `-133.tsv`
- `/tmp/winshipping43-reference-bone-recheck.log`
- `/tmp/winshipping-sdk-replacement.json`
- `/tmp/winshipping43-build-final.log`
- `/tmp/winshipping43-bone-tests-final.log`
- `/tmp/winshipping43-live-geometry-final.log`
