#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I"$repo_root/src" "$repo_root/tests/ui_span_raster_test.cpp" "$repo_root/src/ui/UiDrawList.cpp" "$repo_root/src/ui/BitmapFont.cpp" -o "$build_dir/ui-span-raster-test"
"$build_dir/ui-span-raster-test"
