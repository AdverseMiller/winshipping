#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -fexceptions -fno-rtti -DWINSHIPPING_PS4=1 -I"$repo_root/src" "$repo_root/tests/ps4_shell_menu_config_test.cpp" "$repo_root/src/platform/ps4/display/shell/menu/ShellMenuConfig.cpp" "$repo_root/src/app/MenuSettings.cpp" "$repo_root/src/app/MenuSettingsDefaults.cpp" "$repo_root/src/input/AimKey.cpp" "$repo_root/src/aim/AimFov.cpp" "$repo_root/src/items/ItemRarityFilter.cpp" "$repo_root/src/items/ItemBlacklist.cpp" "$repo_root/src/items/ItemKeywordWhitelist.cpp" "$repo_root/src/world/VehicleTypes.cpp" "$repo_root/src/math/Finite.cpp" -o "$build_dir/ps4-shell-menu-config-test"
"$build_dir/ps4-shell-menu-config-test"
