#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=$(mktemp -- /tmp/winshipping-mac-slot-resolver-test.XXXXXX)
trap 'rm -f -- "$output"' EXIT
clang -std=c11 -O2 -Wall -Wextra -Werror -I"$repo_root/src" "$repo_root/tests/ps4_mac_slot_resolver_test.c" "$repo_root/src/platform/ps4/mac/MacSlotResolver.c" -o "$output"
"$output"
