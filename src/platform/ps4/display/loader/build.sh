#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../.." && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
expected_pid=${WINSHIPPING_EXPECTED_SHELL_PID:?Set WINSHIPPING_EXPECTED_SHELL_PID to the inspected SceShellUI PID}
output_dir=${PS4_SHELL_LOADER_OUTPUT_DIR:-$repo_root/build/ps4-shell-loader-probe}

if [[ ! $expected_pid =~ ^[1-9][0-9]*$ ]]; then
    printf 'Expected SceShellUI PID must be a positive integer\n' >&2
    exit 1
fi
if [[ ! -f $payload_sdk/linker.x ]]; then
    printf 'Missing PS4 payload linker script: %s\n' "$payload_sdk/linker.x" >&2
    exit 1
fi

mkdir -p -- "$output_dir"
cc -std=c11 -O2 -fPIC -fpie -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -march=btver2 -m64 -mabi=sysv -Wall -Wextra -Werror -DWINSHIPPING_EXPECTED_SHELL_PID="$expected_pid" -c "$source_dir/Probe.c" -o "$output_dir/Probe.o"
ld -pie --no-dynamic-linker -e _start -T "$payload_sdk/linker.x" -o "$output_dir/ShellLoaderProbe.elf" "$output_dir/Probe.o"
if readelf -r "$output_dir/ShellLoaderProbe.elf" | grep -Eq 'R_X86_64_(64|GLOB_DAT|JUMP_SLOT)'; then
    printf 'Shell loader probe has relocations unsupported by ps4debug-NG\n' >&2
    exit 1
fi
printf 'PS4 ShellUI resolver ELF: %s\n' "$output_dir/ShellLoaderProbe.elf"
