#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT

sources=(
    "$repo_root/tests/ps4_shell_shared_menu_test.cpp"
    "$repo_root/src/platform/ps4/display/shell/menu/ShellMenu.cpp"
    "$repo_root/src/platform/ps4/display/shell/menu/ShellMenuConfig.cpp"
    "$repo_root/src/platform/ps4/display/shell/ShellMenuPlacement.c"
    "$repo_root/src/platform/ps4/input/PadMenuSession.cpp"
    "$repo_root/src/platform/ps4/input/PadInput.cpp"
    "$repo_root/src/platform/ps4/transport/RasterFrame.cpp"
    "$repo_root/src/ui/ControlMenu.cpp"
    "$repo_root/src/ui/ColorPicker.cpp"
    "$repo_root/src/ui/UiDrawList.cpp"
    "$repo_root/src/ui/BitmapFont.cpp"
    "$repo_root/src/app/MenuSettingsDefaults.cpp"
    "$repo_root/src/math/Finite.cpp"
    "$repo_root/src/input/AimKey.cpp"
    "$repo_root/src/aim/AimFov.cpp"
    "$repo_root/src/items/ItemRarityFilter.cpp"
    "$repo_root/src/items/ItemBlacklist.cpp"
    "$repo_root/src/items/ItemKeywordWhitelist.cpp"
    "$repo_root/src/overlay/Color.cpp"
    "$repo_root/src/world/VehicleTypes.cpp"
)
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -fexceptions -fno-rtti -DWINSHIPPING_PS4=1 -I"$repo_root/src" -c "$repo_root/src/app/MenuSettings.cpp" -o "$build_dir/MenuSettings.o"
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DWINSHIPPING_PS4=1 -I"$repo_root/src" "${sources[@]}" "$build_dir/MenuSettings.o" -o "$build_dir/ps4-shell-shared-menu-test"
WINSHIPPING_SHELL_SHARED_MENU_CONFIG="$build_dir/config.ini" "$build_dir/ps4-shell-shared-menu-test"
