#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to an extracted OpenOrbis release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to the local GoldHEN_Plugins_SDK checkout}
output_dir=${PS4_PROBE_OUTPUT_DIR:-$repo_root/build/ps4-display-link-probe}

for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$toolchain/lib/libSceGnmDriver.so" "$toolchain/lib/libSceVideoOut.so" "$toolchain/lib/libScePad.so" "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/libGoldHEN_Hook.a"; do
    if [[ ! -f $required ]]; then
        printf 'Missing PS4 toolchain component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
clang --target=x86_64-pc-freebsd12-elf -fPIC -ffreestanding -nostdlib -isysroot "$toolchain" -isystem "$toolchain/include" -c "$source_dir/PrxLinkProbe.c" -o "$output_dir/PrxLinkProbe.o"
ld.lld "$goldhen_sdk/build/crtprx.o" "$output_dir/PrxLinkProbe.o" -o "$output_dir/PrxLinkProbe.elf" -m elf_x86_64 -pie -e _init --script "$toolchain/link.x" --eh-frame-hdr -L"$toolchain/lib" -L"$goldhen_sdk" -lSceLibcInternal -lSceGnmDriver -lSceVideoOut -lScePad -lGoldHEN_Hook -lkernel -lSceSysmodule -lSceSystemService -lSceUserService
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/PrxLinkProbe.elf" -out="$output_dir/PrxLinkProbe.oelf" -lib="$output_dir/PrxLinkProbe.prx" --paid 0x3800000000000011
printf 'PS4 import/link/package probe: %s\n' "$output_dir/PrxLinkProbe.prx"
