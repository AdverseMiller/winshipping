# Target 43.00 native offset evidence

Analysis is offline and read-only. Function identities and fresh ExecFunction pointers came from `/tmp/winshipping43-native-function-objects.json` and `/tmp/winshipping43-native-function-pointers.log`. Captured image: `/tmp/fortnite-current-live.pe`, SHA-256 `a4aa2a25b223fb4f374e743ce8264e5c0ecd71b4251c72c49444ccf3cde00161`, module base `0x7ff722120000`. The capture contains zero-filled holes, which are treated as missing evidence.

| Field | Observed offset and width | Evidence |
| --- | --- | --- |
| RotationInput.Pitch | `APlayerController + 0x4b8`, 64-bit double | AddPitchInput native implementation RVA `0x1f3ce0`; argument converted with `CVTSS2SD`, then `ADDSD`/`MOVSD` access `+0x4b8`. |
| RotationInput.Yaw | `APlayerController + 0x4c0`, 64-bit double | AddYawInput native implementation RVA `0x187556`; independent `CVTSS2SD`, `ADDSD`/`MOVSD` access `+0x4c0`. |
| RotationInput block | `+0x4b8`, 24 bytes | Derived pitch override RVA `0x1f3bdc` calls native pitch and copies 16 bytes at `+0x4b8` plus 8 bytes at `+0x4c8` through a modifier. Roll's numeric store still needs its own implementation evidence. |
| World time seconds | `UWorld + 0x7b8`, 64-bit double | Fresh GetGameTimeInSeconds/GetTimeSeconds ExecFunction is RVA `0x43b8bfa`; RVA `0x43b8d7f` resolves the context world, `0x43b8d89` loads `MOVSD [world+0x7b8]`, and `0x43b8d96` stores the double result. |

The old `RotationInput + 0x4b0` is contradicted by the complete current SDK: `+0x4b0` is the `NetConnection` object pointer. The native values above were derived independently from current scale members and decoded machine instructions, not by adding eight to an old field.

## Exact wrapper linkage

`Engine.PlayerController.AddPitchInput` is object `0x7ff73a5274d0`, ExecFunction `0x7ff72680283a` (RVA `0x46e283a`). Its wrapper takes the float argument from the VM stack with `MOVSS` at RVA `0x46e29a8` and calls the object's virtual slot `+0xcd0` at `0x46e29b4`.

`Engine.PlayerController.AddYawInput` is object `0x7ff73a527790`, ExecFunction `0x7ff726802cc6` (RVA `0x46e2cc6`). Its wrapper takes the float argument with `MOVSS` at RVA `0x46e2e34` and calls virtual slot `+0xcd8` at `0x46e2e40`.

The captured image contains exactly one pointer to native pitch `0x7ff722313ce0` at RVA `0x155b71e0`, adjacent to native yaw `0x7ff7222a7556` at RVA `0x155b71e8`. Their placement agrees with slots `+0xcd0`/`+0xcd8` in that captured vtable. Fresh CDO vptrs reported by the parent are different (`Engine.PlayerController`: `0x7ff736789b50`; `FortPlayerControllerAthena`: `0x7ff73787bf20`), and their current slot bytes were unavailable in the first direct read. The actual CDO dispatch linkage is therefore pending recovery; this record does not claim those fresh slot reads succeeded.

## Native instructions

Pitch RVA `0x1f3ce0` saves `this` in `rsi` and the float argument in `xmm6`. It optionally multiplies by the reflected `InputPitchScale` at `+0x4d4`:

```asm
0x1f3d0f  mulss xmm6, dword ptr [rsi + 0x4d4]
0x1f3d17  cvtss2sd xmm0, xmm6
0x1f3d1b  addsd xmm0, qword ptr [rsi + 0x4b8]
0x1f3d23  movsd qword ptr [rsi + 0x4b8], xmm0
```

Yaw RVA `0x187556` independently saves `this` in `rsi` and the float argument in `xmm6`, optionally multiplying by reflected `InputYawScale` at `+0x4d0`:

```asm
0x187585  mulss xmm6, dword ptr [rsi + 0x4d0]
0x18758d  cvtss2sd xmm0, xmm6
0x187591  addsd xmm0, qword ptr [rsi + 0x4c0]
0x187599  movsd qword ptr [rsi + 0x4c0], xmm0
```

Derived pitch override RVA `0x1f3bdc` calls pitch at `0x1f3bf4`, then optionally copies and restores the accumulator through a modifier:

```asm
0x1f3ca4  mov rax, qword ptr [rsi + 0x4c8]
0x1f3cb0  mov qword ptr [rdi + 0x10], rax
0x1f3cb4  movups xmm0, xmmword ptr [rsi + 0x4b8]
0x1f3cbb  movaps xmmword ptr [rdi], xmm0
0x1f3cc1  call 0x7ff72d02bc58
0x1f3cc6  mov rax, qword ptr [rdi + 0x10]
0x1f3cca  mov qword ptr [rsi + 0x4c8], rax
0x1f3cd4  movups xmmword ptr [rsi + 0x4b8], xmm0
```

## Remaining evidence needed

- Actual CDO or live-controller virtual targets at `+0xcd0`/`+0xcd8`.
- AddRollInput wrapper and its native target; candidate next slot points to absent code page RVA `0xe146000`.
- ComponentToWorld wrapper page RVA `0x42aa000` is absent. The WasRecentlyRendered wrapper page is absent too, but render timestamp semantics have since been independently proved from the native screen-state selector below.
- Camera GetFOVAngle wrapper page RVA `0xe13c000`, currently absent.
- GetBoneTransform wrapper is present at RVA `0x42a30b6`; it calls mesh virtual slot `+0x4d8` and returns/copies `0x60` bytes. Its actual mesh virtual target is needed before identifying bone storage.

Reproduce disassembly using `/tmp/disassemble-captured <rva> <length>`. Supporting machine-readable observations and focused disassembly are `/tmp/winshipping43-native-field-analysis.json` and `/tmp/winshipping43-native-field-disassembly.txt`.

## Specific on-disk code-site check

`/tmp/fortnite-43.00-59596594.exe` has a file-backed first section mapping raw offsets equal to RVAs for all queried code sites. At WasRecentlyRendered RVA `0x4293468`, disk bytes start `d73b6c9766b851d213ee37c044c52d70`; the decoded capture has a missing zero-filled page there. Disk bytes were checked against two positive controls whose native instructions are available in the capture: AddPitchInput wrapper RVA `0x46e283a` starts disk `2ea157c09dac29d3` versus captured `4157415656575348`; native pitch RVA `0x1f3ce0` starts disk `2d2ab5ab5cf3fbba` versus captured `564883ec300f2974`. Thus the specific disk locations do not supply the corresponding decoded machine instructions; this conclusion is based on actual bytes and correct PE raw mapping, not a blanket assumption about every executable section.

## Level actor discovery

The fresh SDK has `UObject` size `0x28`, `ScriptStruct Engine.Url` size `0x68`, and `ULevel.OwningWorld` offset `0xc0` (`ULevel` total size `0x360`). Historical discovery assumed an embedded FURL immediately after UObject and searched `[0x90,0xc0)`, which excluded the actual field. The corrected dumper scans within the reflected Level object bounds and checks complete indexed Actor membership, ownership, required WorldSettings/LevelScriptActor identities, and independent levels. Reflected non-Actor arrays are excluded.

Final generation discovered `ULevel::Actors = 0x208` with complete indexed-actor coverage across seven independently owned levels, containing `209`, `6`, `8`, `15`, `15`, `24`, and `98` actors. The first header was Data `0x7fefa4222b40`, Num `209`, Max `218`. The generated `ULevel` declaration and consumer now both use `0x208`. The discovery does not use this result as a fixed input or rely on the old FURL adjacency assumption. The `level-actors` regression suite covers varied offsets, incomplete membership, ownership errors, and ambiguous candidates.

## Render timestamp semantics recovered independently

The native selector at RVA `0xe3eab` tests `USkinnedMeshComponent::bUseScreenRenderStateForUpdate`, established by the fresh SDK at `+0x7e1`, bit5. With that flag clear it loads `MOVSS [mesh+0x2e8]` at `0xe3ebe`; with the screen flag set it loads `MOVSS [mesh+0x2ec]` at `0xe3ee9`. It converts the float timestamp to double, compares against the component's owning `World+0x7b8`, and writes the reflected `bRecentlyRendered` bit1 at `mesh+0x7e1` (`0xe3f23..0xe3f30`). A duplicate selector at `0x6e3e30` independently uses `+0x2e8` when the screen flag is clear and `+0x2ec` when set. The always-visible branch at `mesh+0x2f8` bit0 bypasses stored timestamps and uses current world time; it must not be confused with either numeric lane.

This proves `LastRenderTime=+0x2e8` and `LastRenderTimeOnScreen=+0x2ec`, both float32, without relying on member order or old offsets. Parent read-only samples found both lanes at `22923.044921875` against owning World seconds `22923.04549`; the mesh's `+0x2e0` SceneProxy pointer matches the duplicate legacy pointer at `+0x548`. Independent dossier: `/tmp/winshipping43-render-timestamp-code-proof.md`.
