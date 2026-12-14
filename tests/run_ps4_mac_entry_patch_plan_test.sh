#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=$(mktemp -- /tmp/winshipping-mac-entry-test.XXXXXX)
trap 'rm -f -- "$output"' EXIT
clang -std=c11 -O2 -Wall -Wextra -Werror -I"$repo_root/src" "$repo_root/tests/ps4_mac_entry_patch_plan_test.c" "$repo_root/src/platform/ps4/mac/EntryPatchPlan.c" -o "$output"
"$output"
