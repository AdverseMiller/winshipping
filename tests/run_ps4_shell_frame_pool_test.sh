#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=$(mktemp -d)
trap 'rm -rf -- "$build_dir"' EXIT
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pthread -I"$repo_root/src" "$repo_root/tests/ps4_shell_frame_pool_test.c" "$repo_root/src/platform/ps4/display/shell/ShellFramePool.c" -o "$build_dir/ps4-shell-frame-pool-test"
"$build_dir/ps4-shell-frame-pool-test"
