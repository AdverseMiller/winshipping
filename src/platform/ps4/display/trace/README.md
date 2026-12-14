# PS4 VideoOut resolution and trace probes

**Status:** `VideoOutResolve.prx` is a read-only import-resolution probe, built locally and not yet loaded on the console. `VideoOutTrace.prx` is an experimental detour package. **Do not load the detour package.** The current GoldHEN hook library writes to live code after an unchecked, unaligned `sceKernelMprotect` call; its trampoline copy cannot relocate RIP-relative instructions, and safe concurrent unload has not been established. The trace is retained as an implementation scaffold pending a checked hook writer and target-specific review.

Both packages gate on target title `CUSA07022` and package version `05.28`. The live internal build marker was separately read as `++Fortnite+Release-43.11-CL-60687381` on 2026-11-28; recheck it after any game update. Neither package draws, reads a framebuffer, submits GPU work, changes call arguments, or changes return values.

## Build

Use the official [OpenOrbis v0.5.4 release](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4) and a built [GoldHEN Plugins SDK](https://github.com/GoldHEN/GoldHEN_Plugins_SDK). The pinned `toolchain-llvm-18.tar.gz` archive has SHA-256 `3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526`.

```sh
OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK src/platform/ps4/display/trace/build-resolve.sh
OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK src/platform/ps4/display/trace/build.sh
```

The packages are `build/ps4-videoout-resolve/VideoOutResolve.prx` and `build/ps4-videoout-trace/VideoOutTrace.prx`. Build and PRX packaging are local results only. No console load has been performed.

## Resolution-only capture after review

The resolver calls `sceKernelQueryMemoryProtection` for each imported target, records its address, mapped range, protection, first 32 instruction bytes, whether it resolves outside the probe's own mapping, and a conservative 14-byte prologue check. It installs no hooks, starts no thread, and makes no remote or local code writes. Its log path is `/data/winshipping-videoout-resolve-CUSA07022-<pid>-<epoch>-<suffix>.log`, created exclusively so an earlier capture is never overwritten.

After review, save a copy of `/data/GoldHEN/plugins.ini`, copy the resolver PRX to `/data/GoldHEN/plugins/winshipping-videoout-resolve.prx`, and place that exact path under `[CUSA07022]` in `plugins.ini`; do not put it under `[default]`. Enable the plugin loader and start the current target from a fully closed state. The title-specific format is described in the [GoldHEN plugin repository](https://github.com/GoldHEN/GoldHEN_Plugins_Repository#quick-start). Retrieve the `RESOLVE_BEGIN` through `RESOLVE_END` log, then remove only the resolver's config line and restart the game. A missing log indicates a title/version mismatch or a file-open/load failure, not a safe hook target.

`safe_prologue=1` is necessary but insufficient for detour safety: it rejects mappings that are not readable/executable, local import thunks, relative instructions, and early control flow in the first 14 bytes. It cannot prove target function size, runtime hook compatibility, page-protection behavior, or safe concurrent patching. Inspect the logged bytes and library identity before considering a hook writer.

## Experimental detour trace: blocked from deployment

The trace source covers four typed calls: `sceVideoOutRegisterBuffers`, `sceVideoOutUnregisterBuffers`, `sceVideoOutSubmitFlip`, and `sceGnmSubmitAndFlipCommandBuffers`. OpenOrbis leaves the GNM workload variant untyped; that hook is excluded from this first package. The [VCFG passive discovery source](https://github.com/Melnikoff07/vcfg/blob/main/discovery/source/main.c) suggests a possible ABI, but that is not a console validation for the current target. Request-flip and embedded-submit paths are also not covered.

The saved PID 137 text bytes strengthen two call identifications without establishing a live present path. At `0x3ced487`, the game calls stub `0xd7859a0` with a VideoOut handle, first index zero, an address array, a buffer count, and a stack-built `OrbisVideoOutBufferAttribute*` in the expected `sceVideoOutRegisterBuffers` argument registers. The preceding attribute setup reads format, tiling, width, height, and pitch-related values from runtime structures; their actual values cannot be fixed from this static call. At `0x3cecd53`, the game calls stub `0xd785960` with buffer index `-1`, flip mode `1`, and flip argument zero. This is a blank/clear flip candidate, so it does not prove that ordinary rendered frames use `sceVideoOutSubmitFlip`. The call to GNM stub `0xd78d620` at `0x3ce1782` passes three stack arguments in addition to register arguments, matching a nine-argument submit-and-flip shape, but its exact symbol and frequency remain unverified. These are offline disassembly observations from one saved image, not runtime traces.

Before any detour is installed, the trace checks GoldHEN's `/data/GoldHEN/config.ini` and requires exactly one `[GameOverlay] FPS_Enabled = 0` entry. This guards against the [reported crash](https://github.com/GoldHEN/GoldHEN/issues/130) when a separate `sceVideoOutSubmitFlip` hook coexists with GoldHEN's FPS counter. A read-only check after the user's 2026-11-28 restart found `FPS_Enabled = 0` and `FPS_Visible = 0`. This clears that one collision gate but **does not clear the unsafe SDK detour implementation**.

The trace checks all four target mappings and prologues before installing any hook, uses x64 absolute jumps, and records installed/missing hook masks. It stores events in a bounded 2048-slot queue, with no file I/O or waiting in the hook path. The writer samples `sceVideoOutGetFlipStatus` once per second and stops after 180 seconds or 8 MiB; it waits up to 500 ms for reserved events and reports `dropped` and `pending_reservations`. `sceKernelGetProcessTime()` supplies process-time microseconds as used by the [Moonlight PS4 port](https://github.com/JaimeJimenezG/Moonlight-ps4/blob/main/src/input/input_pad.c). The log path would be `/data/winshipping-videoout-trace-CUSA07022-<pid>-<epoch>-<suffix>.log`.

The trace attempts best-effort reverse-order detour restoration and joins its writer thread on unload. GoldHEN's current detour library ignores protection errors during restoration and does not synchronize with all possible in-flight branches. This does not make hot unload safe. The detour package must remain undeployed until these issues are addressed and reviewed.

## Offline import-slot audit

`import_slot_audit.py` reads only a captured `maps.json`, `*-text.bin`, and `*-rodata.bin`; it never contacts the console. Run it with the capture directory as its sole argument. Its `raw_call_candidates` are byte-pattern counts, not disassembled call sites or proof of a live rendering path.

The 2026-11-28 PID 137 capture contains 16-byte `FF 25 [RIP+disp32]` import thunks with ten `INT3` pad bytes. The audit resolves 18 thunks into `libSceVideoOut.sprx` and 97 into `libSceGnmDriverForNeoMode.sprx`. Their 8-byte pointer slots are in the executable's rodata mapping, which was `prot=1` (read only) at capture. The captured memory begins with `/libexec/ld-elf.so.1` rather than an ELF header, so no import symbol table is available from these snapshots.

| Inferred import | Eboot thunk VA | Eboot slot VA | Captured library target | Evidence |
|---|---:|---:|---:|---|
| `sceVideoOutRegisterBuffers` | `0x0d7859a0` | `0x110aeac8` | `0x80045f620` | Eboot call at `0x03ced487` is beside the literal registration-error string. |
| `sceVideoOutSubmitFlip` | `0x0d785960` | `0x110aeaa8` | `0x80045f8a0` | Eboot call at `0x03cecd53` passes handle, blank index, VSYNC mode, and zero argument beside the literal flip-error string. |
| Likely `sceGnmSubmitAndFlipCommandBuffers` | `0x0d78d620` | `0x110b2908` | `0x800475690` | Eboot calls at `0x03ce1782` and `0x03ce3566` prepare nine ABI arguments; this is an inference without a resolved import name. |

All addresses in the table belong to that historical `0x00400000` eboot-base capture. Subtract the captured base to get RVAs and require a fresh title, package, build, mapping, thunk-byte, and pointer-target check for any other process. No complete capture for the later PID 71 was available to this offline audit. A pointer swap is structurally narrower than a text detour because the thunk instruction remains intact, but the slot is currently read only. A checked page-aligned permission change, alignment and target comparison, atomic 8-byte compare/exchange, and safe restoration would all need live validation; this audit does not establish that the permission change is allowed or that these calls carry the target game's active presentation path.
