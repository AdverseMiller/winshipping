#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the extracted OpenOrbis release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to the built GoldHEN Plugins SDK}
output_dir=${PS4_IDENTITY_PROBE_OUTPUT_DIR:-$repo_root/build/ps4-identity-probe}

mkdir -p -- "$output_dir"
clang --target=x86_64-pc-freebsd12-elf -std=c11 -O2 -fPIC -ffreestanding -mstackrealign -D_GNU_SOURCE=1 -D__PS4__=1 -Wall -Wextra -Werror -isysroot "$toolchain" -isystem "$toolchain/include" -I"$goldhen_sdk/include" -c "$source_dir/IdentitySlotProbe.c" -o "$output_dir/IdentitySlotProbe.o"
ld.lld "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o" "$output_dir/IdentitySlotProbe.o" -o "$output_dir/IdentitySlotProbe.elf" -m elf_x86_64 -pie -e _init --script "$toolchain/link.x" --eh-frame-hdr -z max-page-size=0x4000 -z common-page-size=0x4000 -L"$toolchain/lib" -L"$goldhen_sdk" -lkernel -lSceLibcInternal -lc --export-dynamic-symbol=plugin_load --export-dynamic-symbol=plugin_unload --export-dynamic-symbol=g_pluginName --export-dynamic-symbol=g_pluginDesc --export-dynamic-symbol=g_pluginAuth --export-dynamic-symbol=g_pluginVersion --export-dynamic-symbol=g_identitySlotProbeResult
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/IdentitySlotProbe.elf" -out="$output_dir/IdentitySlotProbe.oelf" -lib="$output_dir/IdentitySlotProbe.prx" --paid 0x3800000000000011
printf 'Read-only PS4 identity slot probe: %s\n' "$output_dir/IdentitySlotProbe.prx"
