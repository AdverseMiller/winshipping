# PS4 MAC getter paths

## Current Winshipping agent integration

The PS4 headless agent now contains a title-scoped MAC result hook. It patches the `sceNetGetMacAddress` import slots owned by the target game's eboot and EOS modules, leaving the `libSceNet.sprx` function entry and the console's network interface unchanged. The callback calls the original getter first, records its six returned bytes, and substitutes the saved replacement only after a successful interface-zero call whose return address lies in the verified title code mappings. Other callers receive the original result.

The agent checks the process name, `CUSA07022` title ID, and content ID. It discovers module mappings and the getter at runtime, checks the getter's current-firmware code fingerprint, scans bounded read-only module regions for a unique import slot, verifies a PLT jump and call into that slot, then atomically replaces the eight-byte slot. A missing, ambiguous, or changed mapping fails closed. The EOS slot can be installed after EOS loads. This removes hardcoded game slot and call offsets, though a game update that changes the import structure may still require a code change. The getter fingerprint also needs review after a PS4 firmware update.

The replacement remains in `/data/GoldHEN/winshipping/mac.ini`, using the format below. The agent creates a locally administered unicast address once and reuses it on later launches. It does not replace a malformed file. The ShellUI Misc menu polls the agent and shows `MAC HOOK` state, game and EOS slot state, per-module replacement hits, `REAL` MAC, and `FAKE` MAC. `INSTALLED` means both slots were patched; `LOCAL HIT` means at least one title call received the replacement locally. Neither establishes what an online service received. The agent refuses hot unload after any slot installation; close the current target to retire it. The version-specific gameplay calls retain their separate exact-build guard.

The integrated agent and ShellUI menu build with the OpenOrbis toolchain, and host fixtures cover slot selection, PLT verification, configuration, wire format, and menu rendering. The initial integrated build was loaded on the PS4 and returned replacement bytes to title callers; [the runtime verification record](../../../../docs/ps4-mac-runtime-verification.md) separates that local proof from the unresolved server-side effect. See [the headless agent notes](../../../../docs/ps4-headless-agent.md) for build and protocol details.

## Historical standalone entry hook

This component builds one GoldHEN PRX that intercepts the `sceNetGetMacAddress` function entry inside the current target `CUSA07022`. It does not change the console's network interface or kernel MAC. Before installing, it checks the process name, title, content ID, package `05.28`, internal `43.11-CL-60687381` build string, the eboot call bytes, the import pointer's `libSceNet.sprx` map, and the exact eight-byte getter prologue captured from this build. Any mismatch leaves the hook inactive.

The callback calls the original getter through a trampoline. It changes only the six returned MAC bytes after a successful getter call with interface index zero and a return address matching the audited eboot call at RVA `0x714c08` or EOS call at RVA `0x43a543`. The EOS base is accepted only after its 32-byte text signature matches. All other callers retain the original result and status. The second getter argument is an interface index in both audited calls; each passes zero. It is not a six-byte output length.

The replacement is a locally administered unicast address kept in `/data/GoldHEN/winshipping/mac.ini`:

```ini
[mac]
address=02:11:22:33:44:55
```

The example is a format example, not a production identity. The plugin accepts an existing valid file or creates one from `/dev/urandom` with `O_EXCL` and mode 0600. It never regenerates a valid saved address. A malformed file, unavailable random source, or file error leaves the hook inactive. If creation is interrupted, the partial file is rejected on the next load rather than replaced.

Build with:

```sh
OO_PS4_TOOLCHAIN=/path/to/OpenOrbis GOLDHEN_SDK=/path/to/GoldHEN_Plugins_SDK bash src/platform/ps4/mac/build.sh
```

The output is `build/ps4-mac-hook/WinshippingMacHook.prx`. It must be loaded only under the exact `[CUSA07022]` section of `/data/GoldHEN/plugins.ini`. The exported `g_winshippingMacStats` reports phase `1` during validation, `2` after trampoline preparation, `3` after installation, or `4` on failure. It records call and replacement counts and an error code, never the real or replacement MAC. The PRX refuses hot unload while its entry patch is installed; remove its title plugin entry while the current target is closed, then relaunch to roll back.

The entry patch is an aligned eight-byte compare-and-exchange, replacing four complete prologue instructions with a near jump and three NOPs. The trampoline executes those original eight bytes and jumps back to the getter at byte eight. This avoids the existing GoldHEN detour helper, which cannot relocate the following RIP-relative instruction. The code restores RX protection after installation. An atomic write does not prove safety for a thread already executing inside those eight bytes, and the PS4 API examined here does not expose a documented way to prove whether the `libSceNet` text mapping is private. Offline tests exercise the exact branch/trampoline layout and execute an equivalent host function through the patch; they do not constitute a console result.

## Live status, 2026-12-01

The exact target version 05.28 guard passed, but the live PS4 did not install the entry patch. The diagnostic reported phase 4, error -3, observed protection 5 (read/execute), zero intercepted calls, zero replacements, and unchanged getter entry bytes. The current code aborts when the `libSceNet` page does not become read/write/execute. GoldHEN's sample detour ignores its protection-call result, so it does not establish that this system library can be patched. The title's GoldHEN plugin list was restored to its previous contents after this result; the MAC hook does not load on future the current target launches. A process-private mapping guarantee and concurrent-entry safety would need to be established before attempting a different entry-patching method.
