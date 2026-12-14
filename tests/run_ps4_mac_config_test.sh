#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=$(mktemp -- /tmp/winshipping-mac-config-test.XXXXXX)
trap 'rm -f -- "$output"' EXIT
clang -std=c11 -O2 -Wall -Wextra -Werror -D_GNU_SOURCE=1 -I"$repo_root/src" "$repo_root/tests/ps4_mac_config_test.c" "$repo_root/src/platform/ps4/mac/MacConfig.c" -o "$output"
"$output"
