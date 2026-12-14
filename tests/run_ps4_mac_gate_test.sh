#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=$(mktemp --tmpdir winshipping-ps4-mac-gate.XXXXXX)
trap 'rm -f -- "$output"' EXIT
clang -std=c11 -O2 -Wall -Wextra -Werror -I"$repo_root/src" "$repo_root/tests/ps4_mac_gate_test.c" "$repo_root/src/platform/ps4/mac/MacGate.c" -o "$output"
"$output"
