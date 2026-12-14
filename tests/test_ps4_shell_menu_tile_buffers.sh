#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
test_dir=$(mktemp -d)
trap 'rm -rf -- "$test_dir"' EXIT

"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -Wl,--wrap=malloc -Wl,--wrap=free "$repo_root/tests/ps4_shell_menu_tile_buffers_test.c" "$repo_root/src/platform/ps4/display/shell/MenuTileBuffers.c" -o "$test_dir/menu-tile-buffers-test"
"$test_dir/menu-tile-buffers-test"
python3 "$repo_root/tests/ps4_shell_menu_update_static_test.py"
