#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
temporary_dir=$(mktemp -d)
trap 'rm -rf -- "$temporary_dir"' EXIT

for override in unset historic; do
    if [[ $override == historic ]]; then
        export WINSHIPPING_EXPERIMENTAL_UNSAFE_GAME_PRECHECK=I_ACCEPT_OFFLINE_DIAGNOSTICS_ONLY
    else
        unset WINSHIPPING_EXPERIMENTAL_UNSAFE_GAME_PRECHECK || true
    fi
    if PS4_PAYLOAD_SDK="$temporary_dir/sdk" WINSHIPPING_EXPECTED_SOURCE_PID=45 WINSHIPPING_EXPECTED_GAME_PID=71 PS4_GAME_PRECHECK_OUTPUT_DIR="$temporary_dir/output" "$source_dir/build-game-precheck.sh" >"$temporary_dir/$override.log" 2>&1; then
        printf 'Retired GamePrecheck build unexpectedly succeeded with override=%s\n' "$override" >&2
        exit 1
    fi
    if ! grep -q 'GamePrecheck is retired' "$temporary_dir/$override.log"; then
        printf 'Retired GamePrecheck build did not explain the refusal\n' >&2
        exit 1
    fi
    if [[ -e $temporary_dir/output ]]; then
        printf 'Retired GamePrecheck build created an output directory\n' >&2
        exit 1
    fi
done
printf 'Retired GamePrecheck build remains disabled\n'
