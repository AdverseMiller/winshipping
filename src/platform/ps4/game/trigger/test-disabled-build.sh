#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
temporary_dir=$(mktemp -d)
trap 'rm -rf -- "$temporary_dir"' EXIT

for action in load scene-send runtime-start; do
    if PS4_PAYLOAD_SDK="$temporary_dir/sdk" WINSHIPPING_EXPECTED_GAME_PID=71 WINSHIPPING_GAME_ACTION="$action" PS4_GAME_TRIGGER_OUTPUT_DIR="$temporary_dir/output" "$source_dir/build.sh" >"$temporary_dir/$action.log" 2>&1; then
        printf 'Retired game trigger unexpectedly built action=%s\n' "$action" >&2
        exit 1
    fi
    if ! grep -q 'game trigger is retired' "$temporary_dir/$action.log"; then
        printf 'Retired game trigger did not explain the refusal\n' >&2
        exit 1
    fi
    if [[ -e $temporary_dir/output ]]; then
        printf 'Retired game trigger created an output directory\n' >&2
        exit 1
    fi
done
printf 'Retired game trigger build remains disabled\n'
