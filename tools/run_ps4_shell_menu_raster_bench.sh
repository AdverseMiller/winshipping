#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT

sources=(
    "$repo_root/tools/bench_ps4_shell_menu_raster.cpp"
    "$repo_root/src/platform/ps4/display/shell/menu/ShellMenu.cpp"
    "$repo_root/src/platform/ps4/input/PadMenuSession.cpp"
    "$repo_root/src/platform/ps4/input/PadInput.cpp"
    "$repo_root/src/ui/ControlMenu.cpp"
    "$repo_root/src/ui/ColorPicker.cpp"
    "$repo_root/src/ui/UiDrawList.cpp"
    "$repo_root/src/ui/BitmapFont.cpp"
    "$repo_root/src/app/MenuSettingsDefaults.cpp"
    "$repo_root/src/input/AimKey.cpp"
    "$repo_root/src/items/ItemRarityFilter.cpp"
    "$repo_root/src/items/ItemBlacklist.cpp"
    "$repo_root/src/items/ItemKeywordWhitelist.cpp"
    "$repo_root/src/overlay/Color.cpp"
    "$repo_root/src/world/VehicleTypes.cpp"
)
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DWINSHIPPING_PS4=1 -I"$repo_root/src" "${sources[@]}" -o "$build_dir/bench-ps4-shell-menu-raster"
"$build_dir/bench-ps4-shell-menu-raster"
