# PS4 in-game PRX link check

`make ps4-ingame-link-check` builds an inert, separate `build/ps4-ingame-link-check/IngameLinkCheck.prx` with OpenOrbis v0.5.4 and the built GoldHEN Plugins SDK. It uses the same sources and linker inputs as the default `make ps4` artifact at `build/ps4-native-snapshot-probe/NativeSnapshotProbe.prx`.

Both PRXs combine the existing in-game frame presenter and runtime with the opt-in GNM submit callback, passive VideoOut register/unregister/close observers, surface registration tracker, resource owner, native memory and publication adapters, protected submit reads, import inspection, terminal observation/fence, and one-shot RELRO installer. They link against the OpenOrbis GNM Driver and VideoOut stubs. Link-time garbage collection is disabled so uncalled setup and RELRO code remains in the linked module. The default build checks the dynamic callbacks and retained C++ functions, rejects retired detour and bridge symbols, and requires both source and disassembled `plugin_load`/`module_start` to remain inert. The separate link-check script repeats a detailed symbol check in its own artifact.

`plugin_load` and `module_start` still return zero without starting the runtime or installing a hook. This artifact is **link proof only**. It has not been staged, loaded, or run on the console, and it does not demonstrate a visible overlay, safe callback lifetime, RELRO write permission, a usable GNM import, GPU completion, or title stability. The generated `.elf` is the inspected symbol-bearing link product; OpenOrbis `create-fself` packages it as the `.prx`.

For a direct offline run:

```sh
OO_PS4_TOOLCHAIN=/tmp/openorbis-v0.5.4 GOLDHEN_SDK=/home/andrew/programs/ps4-goldhen-rebuild/deps/GoldHEN_Plugins_SDK bash src/platform/ps4/game/build-ingame-link-check.sh
```
