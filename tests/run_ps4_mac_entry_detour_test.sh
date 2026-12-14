#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=$(mktemp -- /tmp/winshipping-mac-detour-test.XXXXXX)
trap 'rm -f -- "$output"' EXIT
clang -std=c11 -O2 -Wall -Wextra -Werror -I"$repo_root/tests/ps4_mac_detour_fakes" -I"$repo_root/src" "$repo_root/tests/ps4_mac_entry_detour_test.c" "$repo_root/src/platform/ps4/mac/EntryPatchPlan.c" "$repo_root/src/platform/ps4/mac/EntryDetour.c" -o "$output"
"$output"
