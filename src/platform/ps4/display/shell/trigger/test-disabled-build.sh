#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
temporary_dir=$(mktemp -d)
trap 'rm -rf -- "$temporary_dir"' EXIT

for script in build.sh build-action.sh; do
    if PS4_SHELL_TRIGGER_OUTPUT_DIR="$temporary_dir/output" PS4_SHELL_ACTION_OUTPUT_DIR="$temporary_dir/output" "$source_dir/$script" >"$temporary_dir/$script.log" 2>&1; then
        printf 'Retired ShellUI trigger unexpectedly built: %s\n' "$script" >&2
        exit 1
    fi
    if ! grep -q 'retired' "$temporary_dir/$script.log"; then
        printf 'Retired ShellUI trigger did not explain the refusal: %s\n' "$script" >&2
        exit 1
    fi
    if [[ -e $temporary_dir/output ]]; then
        printf 'Retired ShellUI trigger created an output directory: %s\n' "$script" >&2
        exit 1
    fi
done
printf 'Retired ShellUI trigger builds remain disabled\n'
