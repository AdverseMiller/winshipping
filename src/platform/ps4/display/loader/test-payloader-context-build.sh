#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
temporary_dir=$(mktemp -d)
trap 'rm -rf -- "$temporary_dir"' EXIT

if PS4_PAYLOAD_SDK="$payload_sdk" WINSHIPPING_EXPECTED_SOURCE_PID=0 PS4_SHELL_PAYLOADER_CONTEXT_OUTPUT_DIR="$temporary_dir/invalid" "$source_dir/build-payloader-context.sh" >"$temporary_dir/invalid.out" 2>&1; then
    printf 'Context build accepted an invalid source PID\n' >&2
    exit 1
fi

PS4_PAYLOAD_SDK="$payload_sdk" WINSHIPPING_EXPECTED_SOURCE_PID=45 PS4_SHELL_PAYLOADER_CONTEXT_OUTPUT_DIR="$temporary_dir/context" "$source_dir/build-payloader-context.sh"
artifact="$temporary_dir/context/ShellPayloaderContext.elf"
if ! readelf -h "$artifact" | grep -q 'Type:.*DYN'; then
    printf 'Context artifact is not a PIE\n' >&2
    exit 1
fi
if readelf -r "$artifact" | grep -q 'R_X86_64_'; then
    printf 'Context artifact contains relocations\n' >&2
    exit 1
fi
if [[ -n $(nm -u "$artifact") ]] || readelf -d "$artifact" 2>/dev/null | grep -q '(NEEDED)'; then
    printf 'Context artifact has external imports\n' >&2
    exit 1
fi
if ! nm "$artifact" | grep -q ' winshippingPayloaderContext$'; then
    printf 'Context readback record is missing\n' >&2
    exit 1
fi
if strings "$artifact" | grep -q '/data/winshipping_.*\.prx'; then
    printf 'Context artifact unexpectedly contains a PRX path\n' >&2
    exit 1
fi
printf 'PayLoader context offline build checks passed\n'
