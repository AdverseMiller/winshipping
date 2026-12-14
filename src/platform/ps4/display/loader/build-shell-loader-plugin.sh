#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to an extracted OpenOrbis release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to the built GoldHEN Plugins SDK}
output_dir=${PS4_SHELL_LOADER_PLUGIN_OUTPUT_DIR:-$repo_root/build/ps4-shell-loader-plugin}

for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$toolchain/lib/libkernel.so" "$toolchain/lib/libSceLibcInternal.so" "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o"; do
    if [[ ! -f $required ]]; then
        printf 'Missing ShellUI loader build component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
# GoldHEN's plugin_load callback entered with an unaligned stack in the first console test.
for source in "$source_dir/ShellLoader.cpp" "$source_dir/ShellLoaderPolicy.cpp"; do
    object="$output_dir/$(basename -- "${source%.cpp}").o"
    clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -Wall -Wextra -Werror -mstackrealign -fPIC -ffreestanding -fno-exceptions -fno-rtti -D_GNU_SOURCE=1 -D__ORBIS__=1 -D__PS4__=1 -nostdinc++ -isysroot "$toolchain" -isystem "$toolchain/include" -isystem "$toolchain/include/c++/v1" -I"$goldhen_sdk/include" -I"$repo_root/src" -c "$source" -o "$object"
done

ld.lld "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o" "$output_dir/ShellLoader.o" "$output_dir/ShellLoaderPolicy.o" -o "$output_dir/ShellLoader.elf" -m elf_x86_64 -pie -e _init --script "$toolchain/link.x" -u plugin_load -u plugin_unload -u g_pluginName -u g_pluginDesc -u g_pluginAuth -u g_pluginVersion --export-dynamic-symbol=plugin_load --export-dynamic-symbol=plugin_unload --export-dynamic-symbol=g_pluginName --export-dynamic-symbol=g_pluginDesc --export-dynamic-symbol=g_pluginAuth --export-dynamic-symbol=g_pluginVersion --eh-frame-hdr -L"$toolchain/lib" -lkernel -lSceLibcInternal -lc
dynamic_symbols=$(readelf -W --dyn-syms "$output_dir/ShellLoader.elf")
for symbol in plugin_load plugin_unload g_pluginName g_pluginDesc g_pluginAuth g_pluginVersion; do
    if ! awk -v expected="$symbol" '$NF == expected && $7 != "UND" {found = 1} END {exit !found}' <<< "$dynamic_symbols"; then
        printf 'ShellUI loader is missing required dynamic export: %s\n' "$symbol" >&2
        exit 1
    fi
done
if readelf -Ws "$output_dir/ShellLoader.elf" | grep -Eq 'UND .* (Detour_|sceKernelMprotect|sceVideoOut)'; then
    printf 'ShellUI loader imports a prohibited hook or display function\n' >&2
    exit 1
fi
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/ShellLoader.elf" -out="$output_dir/ShellLoader.oelf" -lib="$output_dir/ShellLoader.prx" --paid 0x3800000000000011
printf 'PS4 guarded title loader: %s\n' "$output_dir/ShellLoader.prx"
