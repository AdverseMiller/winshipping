#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the extracted OpenOrbis release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to the built GoldHEN Plugins SDK}
output_dir=${PS4_HEADLESS_OUTPUT_DIR:-$repo_root/build/ps4-headless-agent}

for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o"; do
    if [[ ! -f $required ]]; then
        printf 'Missing headless PS4 build component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
sources=("$source_dir/Entry.cpp" "$source_dir/CannonAgent.cpp" "$source_dir/LatestCallMailbox.cpp" "$source_dir/MacHook.cpp" "$source_dir/GameObjects.cpp" "$source_dir/ReflectedCallExecutor.cpp" "$source_dir/CommandWire.cpp" "$repo_root/src/platform/ps4/mac/MacModuleMaps.cpp" "$repo_root/src/platform/ps4/WorldProbe.cpp" "$repo_root/src/platform/ps4/game/TargetGuard.cpp" "$repo_root/src/platform/ps4/game/ExecutableGuardCadence.cpp" "$repo_root/src/platform/ps4/memory/NativeProcessMemory.cpp" "$repo_root/src/platform/ps4/memory/NativeKernelRead.cpp" "$repo_root/src/platform/ps4/ipc/NativeLoopback.cpp" )
objects=()
for source in "${sources[@]}"; do
    object="$output_dir/$(basename -- "${source%.cpp}").o"
    entry_flags=()
    if [[ $source == "$source_dir/Entry.cpp" ]]; then entry_flags=(-mstackrealign); fi
    clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -fPIC -ffreestanding -fno-exceptions -fno-rtti "${entry_flags[@]}" -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -D__ORBIS__=1 -nostdinc++ -isysroot "$toolchain" -isystem "$toolchain/include" -isystem "$toolchain/include/c++/v1" -I"$goldhen_sdk/include" -I"$repo_root/src" -c "$source" -o "$object"
    objects+=("$object")
done

c_sources=("$repo_root/src/platform/ps4/mac/MacConfig.c" "$repo_root/src/platform/ps4/mac/MacSlotResolver.c" "$repo_root/src/platform/ps4/mac/MacPltVerifier.c" "$repo_root/src/platform/ps4/identity_trace/SlotPatch.c")
for source in "${c_sources[@]}"; do
    object="$output_dir/$(basename -- "${source%.c}").o"
    clang --target=x86_64-pc-freebsd12-elf -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -fPIC -ffreestanding -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -D__ORBIS__=1 -isysroot "$toolchain" -isystem "$toolchain/include" -I"$goldhen_sdk/include" -I"$repo_root/src" -c "$source" -o "$object"
    objects+=("$object")
done

ld.lld "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o" "${objects[@]}" -o "$output_dir/WinshippingHeadlessAgent.elf" -m elf_x86_64 -pie -e _init --script "$toolchain/link.x" --eh-frame-hdr -z max-page-size=0x4000 -z common-page-size=0x4000 -L"$toolchain/lib" -lc++ -lc++abi -lunwind -lc -lm -lkernel -lSceLibcInternal -lSceNet -lSceSysmodule --export-dynamic-symbol=plugin_load --export-dynamic-symbol=plugin_unload --export-dynamic-symbol=g_pluginName --export-dynamic-symbol=g_pluginDesc --export-dynamic-symbol=g_pluginAuth --export-dynamic-symbol=g_pluginVersion --export-dynamic-symbol=g_winshippingAgentStats

if readelf -Ws "$output_dir/WinshippingHeadlessAgent.elf" | grep -Eq 'UND .* (sceVideoOut|sceGnm|shell_menu_render_rgba)'; then
    printf 'Headless agent unexpectedly imports display functions\n' >&2
    exit 1
fi
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/WinshippingHeadlessAgent.elf" -out="$output_dir/WinshippingHeadlessAgent.oelf" -lib="$output_dir/WinshippingHeadlessAgent.prx" --paid 0x3800000000000011
printf 'PS4 headless agent: %s\n' "$output_dir/WinshippingHeadlessAgent.prx"
