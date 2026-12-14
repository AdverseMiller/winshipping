#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I"$repo_root/src" "$repo_root/tests/ps4_oriented_cannon_placement_test.cpp" "$repo_root/src/platform/ps4/display/shell/runtime/CannonParkingPlan.cpp" "$repo_root/src/platform/ps4/display/shell/runtime/ManualChestGeometry.cpp" -o "$build_dir/ps4-oriented-cannon-placement-test"
"$build_dir/ps4-oriented-cannon-placement-test"
