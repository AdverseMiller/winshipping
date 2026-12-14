#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the extracted OpenOrbis release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to the built GoldHEN Plugins SDK}
output_dir=${PS4_MAC_HOOK_OUTPUT_DIR:-$repo_root/build/ps4-mac-hook}
for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o"; do
    if [[ ! -f $required ]]; then
        printf 'Missing PS4 MAC hook build component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
sources=("$source_dir/MacPlugin.c" "$source_dir/MacConfig.c" "$source_dir/MacGate.c" "$source_dir/MacTitleGuard.c" "$source_dir/EntryPatchPlan.c" "$source_dir/EntryDetour.c")
objects=()
for source in "${sources[@]}"; do
    object="$output_dir/$(basename -- "${source%.c}").o"
    clang --target=x86_64-pc-freebsd12-elf -std=c11 -O2 -fPIC -ffreestanding -mstackrealign -D_GNU_SOURCE=1 -D__PS4__=1 -Wall -Wextra -Werror -isysroot "$toolchain" -isystem "$toolchain/include" -I"$goldhen_sdk/include" -I"$source_dir" -c "$source" -o "$object"
    objects+=("$object")
done

ld.lld "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o" "${objects[@]}" -o "$output_dir/WinshippingMacHook.elf" -m elf_x86_64 -pie -e _init --script "$toolchain/link.x" --eh-frame-hdr -z max-page-size=0x4000 -z common-page-size=0x4000 -L"$toolchain/lib" -L"$goldhen_sdk" -lkernel -lSceLibcInternal -lc --export-dynamic-symbol=plugin_load --export-dynamic-symbol=plugin_unload --export-dynamic-symbol=g_pluginName --export-dynamic-symbol=g_pluginDesc --export-dynamic-symbol=g_pluginAuth --export-dynamic-symbol=g_pluginVersion --export-dynamic-symbol=g_winshippingMacStats
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/WinshippingMacHook.elf" -out="$output_dir/WinshippingMacHook.oelf" -lib="$output_dir/WinshippingMacHook.prx" --paid 0x3800000000000011
printf 'PS4 MAC hook PRX: %s\n' "$output_dir/WinshippingMacHook.prx"
