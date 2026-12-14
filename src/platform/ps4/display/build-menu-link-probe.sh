#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to an extracted OpenOrbis release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to the local GoldHEN_Plugins_SDK checkout}
output_dir=${PS4_MENU_PROBE_OUTPUT_DIR:-$repo_root/build/ps4-menu-link-probe}

for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$toolchain/lib/libc++.a" "$toolchain/lib/libc.a" "$toolchain/lib/libSceLibcInternal.so" "$goldhen_sdk/build/crtprx.o"; do
    if [[ ! -f $required ]]; then
        printf 'Missing PS4 toolchain component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
sources=("$source_dir/MenuLinkProbe.cpp" "$repo_root/src/platform/ps4/input/PadInput.cpp" "$repo_root/src/platform/ps4/input/PadMenuSession.cpp" "$repo_root/src/ui/UiDrawList.cpp" "$repo_root/src/ui/BitmapFont.cpp" "$repo_root/src/ui/ControlMenu.cpp" "$repo_root/src/ui/ColorPicker.cpp" "$repo_root/src/items/ItemKeywordWhitelist.cpp" "$repo_root/src/items/ItemBlacklist.cpp" "$repo_root/src/items/ItemRarityFilter.cpp" "$repo_root/src/world/VehicleTypes.cpp" "$repo_root/src/overlay/Color.cpp" "$repo_root/src/input/AimKey.cpp" "$repo_root/src/app/MenuSettings.cpp" "$repo_root/src/app/MenuSettingsDefaults.cpp" "$repo_root/src/platform/ps4/ConfigPath.cpp")
objects=()
for source in "${sources[@]}"; do
    object="$output_dir/$(basename -- "${source%.cpp}").o"
    clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -fPIC -ffreestanding -fexceptions -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -ffunction-sections -fdata-sections -nostdinc++ -isysroot "$toolchain" -isystem "$toolchain/include" -isystem "$toolchain/include/c++/v1" -I"$repo_root/src" -c "$source" -o "$object"
    objects+=("$object")
done

ld.lld "$goldhen_sdk/build/crtprx.o" "${objects[@]}" -o "$output_dir/MenuLinkProbe.elf" -m elf_x86_64 -pie -e _init --gc-sections --script "$toolchain/link.x" --eh-frame-hdr -L"$toolchain/lib" -lc++ -lc -lSceLibcInternal -lkernel -lSceSysmodule
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/MenuLinkProbe.elf" -out="$output_dir/MenuLinkProbe.oelf" -lib="$output_dir/MenuLinkProbe.prx" --paid 0x3800000000000011
printf 'PS4 shared-menu C++ link/package probe: %s\n' "$output_dir/MenuLinkProbe.prx"
