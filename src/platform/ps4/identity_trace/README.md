# PS4 title identity call trace

This diagnostic records whether the current target `CUSA07022` version `05.28` resolves selected identity getters through `sceKernelDlsym` and, for getters with verified one-pointer signatures, whether it calls the returned function pointers. It records counts and return statuses only. It never reads, logs, stores, or changes identifier bytes.

The first prototype used GoldHEN's executable-code detour helper. Its first live launch crashed before logging or installing a hook because the loader called `plugin_load` with a misaligned stack. The crash froze the console and required a reboot. That prototype was removed from the console and replaced in source with an import-slot tracer. Both its entry and callback compilation units now use stack realignment. The old detour library and `libSceOpenPsId` are absent from the new build.

## Evidence and coverage

A read-only audit of the mounted the current target executable and all five bundled title PRXs found no direct import of `sceKernelGetOpenPsId`, `sceKernelGetIdPs`, `sceKernelGetOpenPsIdForSystem`, `sceKernelGetHwSerialNumber`, or `libSceOpenPsId`. Positive control imports `scePadRead` and `sceVideoOutSubmitFlip` were present. The executable and EOS SDK PRX both import `sceKernelDlsym`. Their PLT relocations identify import slots at executable RVA `0x10cae010` and EOS RVA `0x169f2a8`; a normal live launch showed both slots pointing to `0x80002c710` in `libkernel.sprx`. The executable's `sceKernelLoadStartModule` slot is at RVA `0x10cae060` and pointed to `0x80002bb00`.

A separate no-hook startup probe loaded without a crash. Its exported result reported title base `0x400000`, module-list count `3`, and a valid executable Dlsym slot. EOS was absent from the module list at probe startup, then appeared later in the process map. The active tracer therefore patches the executable's Dlsym and module-loader import slots at startup. After a module load, it looks for EOS and patches its Dlsym slot. Each patch checks the exact title version, original target address, read-only slot mapping, executable target mapping, aligned eight-byte slot, and atomic compare/exchange. The EOS fallback base is checked against 32 bytes of the current EOS code before use. It restores page protection after each pointer replacement and rolls back a partial startup installation. No shared executable code is patched.

The exported `g_identityTraceStats` is the authoritative counter source when KLog is unavailable. `phase=2` means the executable slots were installed; `phase=3` means EOS was also installed. `installedMask` bits 0, 1, and 2 identify executable Dlsym, executable module-load, and EOS Dlsym slots. `eosAttachedAtUs` marks when EOS coverage began. A zero count says nothing about calls before its corresponding slot was installed, calls from other modules, direct syscalls, or platform services. `sceKernelGetHwSerialNumber` has no verified call signature, so the tracer records its lookup attempts but does not replace or call that function pointer.

The first live import-slot trace loaded into a normal target session and sampled 60 times over 133 seconds, including a match transition. The final result was `phase=3`, `installedMask=7`, `lastError=0`, `moduleLoadCalls=2`, and zero executable or EOS Dlsym calls, identity-getter lookups, and wrapped getter calls. The module-loader callback confirms that import-slot interception executed; the zero Dlsym counts apply only to the monitored slots after installation. They do not establish that the title never queried platform identity. The matching capture is in `build/ps4-identity-trace/live-counters.jsonl`.

An all-syscall trace would require a separate kernel-side facility. The installed ps4debug protocol exposes breakpoints and instruction stepping, not an `strace`-style syscall event stream. Such a trace would see kernel crossings from the title process, but a platform-library call or a request handled by another service need not appear as a named title syscall. For the next diagnostic, record call counts at the title's direct PSN and authentication imports before considering kernel-wide instrumentation. Keep argument and return-value contents out of these counters.

## Build and read counters

Build with the OpenOrbis toolchain and built GoldHEN Plugins SDK:

```sh
OO_PS4_TOOLCHAIN=/path/to/OpenOrbis GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK bash src/platform/ps4/identity_trace/build.sh
```

`build/ps4-identity-trace/IdentityTrace.prx` is experimental and must be staged only under `[CUSA07022]` after backing up `/data/GoldHEN/plugins.ini`. Do not load it under `[default]`. The no-hook probe is built with `build-probe.sh` and must be removed from the console before staging the active tracer.

When the tracer is running, read its counters without relying on KLog:

```sh
PYTHONPATH=/path/to/ps4-remote-workflow/src python3 src/platform/ps4/identity_trace/read_stats.py --host 192.168.40.119 --output build/ps4-identity-trace/stats.json
```

`read_stats.py` verifies the foreground title and version, resolves the exported stats symbol from the matching local ELF, and reads that struct through ps4debug. It reports counts and addresses, never identifier bytes. `tests/run_ps4_identity_slot_patch_test.sh` exercises the atomic patch and rollback paths with a fake protected page.
