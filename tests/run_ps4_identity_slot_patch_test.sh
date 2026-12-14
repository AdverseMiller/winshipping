#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=${TMPDIR:-/tmp}/winshipping-ps4-identity-slot-patch-test
clang -std=c11 -O2 -Wall -Wextra -Werror -I"$repo_root/tests/ps4_identity_trace_fakes" -I"$repo_root/src" "$repo_root/tests/ps4_identity_slot_patch_test.c" "$repo_root/src/platform/ps4/identity_trace/SlotPatch.c" -o "$output"
"$output"
