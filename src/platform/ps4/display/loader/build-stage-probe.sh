#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../.." && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
output_dir=${PS4_STAGE_PROBE_OUTPUT_DIR:-$repo_root/build/ps4-shell-stage-probe}

if [[ ! -f $payload_sdk/linker.x ]]; then
    printf 'Missing PS4 payload linker script: %s\n' "$payload_sdk/linker.x" >&2
    exit 1
fi

mkdir -p -- "$output_dir"
cc -std=c11 -O2 -fPIC -fpie -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -march=btver2 -m64 -mabi=sysv -Wall -Wextra -Werror -c "$source_dir/StageProbe.c" -o "$output_dir/StageProbe.o"
ld -pie --no-dynamic-linker -e _start -T "$payload_sdk/linker.x" -o "$output_dir/StageProbe.elf" "$output_dir/StageProbe.o"
if readelf -r "$output_dir/StageProbe.elf" | grep -Eq 'R_X86_64_(64|GLOB_DAT|JUMP_SLOT)'; then
    printf 'Stage probe has relocations unsupported by ps4debug-NG\n' >&2
    exit 1
fi
if readelf -Ws "$output_dir/StageProbe.elf" | grep -Eq 'UND +[[:alnum:]_]'; then
    printf 'Stage probe has unresolved imports\n' >&2
    exit 1
fi
printf 'PS4 ShellUI stage probe ELF: %s\n' "$output_dir/StageProbe.elf"
