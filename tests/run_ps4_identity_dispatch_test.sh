#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
output=${TMPDIR:-/tmp}/winshipping-ps4-identity-dispatch-test
clang -std=c11 -O2 -Wall -Wextra -Werror -I"$repo_root/tests/ps4_identity_dispatch_fakes" -I"$repo_root/src" "$repo_root/tests/ps4_identity_dispatch_test.c" -o "$output"
"$output"
