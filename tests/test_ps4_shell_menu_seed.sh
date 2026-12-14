#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=${TMPDIR:-/tmp}/winshipping-menu-seed-test-$$
trap 'rm -f -- "$output"' EXIT
${CC:-cc} -std=c11 -O2 -Wall -Wextra -Werror -I"$repo_root/tests/ps4_shell_seed_fakes" "$repo_root/tests/ps4_shell_menu_seed_test.c" "$repo_root/src/platform/ps4/display/shell/MenuSeedPng.c" -o "$output"
"$output"
