#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the extracted OpenOrbis v0.5.4 release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to a built GoldHEN_Plugins_SDK checkout}
output_dir=${PS4_TRACE_OUTPUT_DIR:-$repo_root/build/ps4-videoout-trace}

for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$toolchain/lib/libSceVideoOut.so" "$toolchain/lib/libSceGnmDriver.so" "$toolchain/lib/libSceLibcInternal.so" "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/libGoldHEN_Hook.a"; do
    if [[ ! -f $required ]]; then
        printf 'Missing PS4 toolchain component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
for source in HookSafety.c TraceLog.c VideoOutTrace.c; do
    clang --target=x86_64-pc-freebsd12-elf -std=c11 -O2 -fPIC -ffreestanding -D_GNU_SOURCE=1 -D__PS4__=1 -Wall -Wextra -Werror -isysroot "$toolchain" -isystem "$toolchain/include" -I"$goldhen_sdk/include" -I"$source_dir" -c "$source_dir/$source" -o "$output_dir/${source%.c}.o"
done

ld.lld "$goldhen_sdk/build/crtprx.o" "$output_dir/HookSafety.o" "$output_dir/TraceLog.o" "$output_dir/VideoOutTrace.o" -o "$output_dir/VideoOutTrace.elf" -m elf_x86_64 -pie -e _init --script "$toolchain/link.x" --eh-frame-hdr -L"$toolchain/lib" -L"$goldhen_sdk" -lGoldHEN_Hook -lSceVideoOut -lSceGnmDriver -lSceLibcInternal -lkernel -lSceSysmodule -lc
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/VideoOutTrace.elf" -out="$output_dir/VideoOutTrace.oelf" -lib="$output_dir/VideoOutTrace.prx" --paid 0x3800000000000011
printf 'Passive PS4 VideoOut trace PRX: %s\n' "$output_dir/VideoOutTrace.prx"
