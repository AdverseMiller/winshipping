#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../.." && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
expected_pid=${WINSHIPPING_EXPECTED_SOURCE_PID:?Set WINSHIPPING_EXPECTED_SOURCE_PID to the freshly inspected PayLoader source PID}
output_dir=${PS4_SHELL_PAYLOADER_CONTEXT_OUTPUT_DIR:-$repo_root/build/ps4-shell-payloader-context}

if [[ ! $expected_pid =~ ^[1-9][0-9]*$ ]]; then
    printf 'Expected PayLoader source PID must be a positive integer\n' >&2
    exit 1
fi
if [[ ! -f $payload_sdk/linker.x ]]; then
    printf 'Missing PS4 payload linker script: %s\n' "$payload_sdk/linker.x" >&2
    exit 1
fi

mkdir -p -- "$output_dir"
cc -std=c11 -O2 -fPIC -fpie -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -march=btver2 -m64 -mabi=sysv -Wall -Wextra -Werror -DWINSHIPPING_EXPECTED_SOURCE_PID="$expected_pid" -c "$source_dir/PayloaderContext.c" -o "$output_dir/PayloaderContext.o"
ld -pie --no-dynamic-linker -e _start -T "$payload_sdk/linker.x" -o "$output_dir/ShellPayloaderContext.elf" "$output_dir/PayloaderContext.o"
if readelf -r "$output_dir/ShellPayloaderContext.elf" | grep -E 'R_X86_64_' | grep -Ev 'R_X86_64_RELATIVE([[:space:]]|$)'; then
    printf 'Shell PayLoader context ELF has unsupported relocations\n' >&2
    exit 1
fi
if [[ -n $(nm -u "$output_dir/ShellPayloaderContext.elf") ]]; then
    printf 'Shell PayLoader context ELF has unresolved imports\n' >&2
    exit 1
fi
if readelf -d "$output_dir/ShellPayloaderContext.elf" 2>/dev/null | grep -q '(NEEDED)'; then
    printf 'Shell PayLoader context ELF has dynamic dependencies\n' >&2
    exit 1
fi
printf 'PS4 PayLoader source context ELF: %s\n' "$output_dir/ShellPayloaderContext.elf"
