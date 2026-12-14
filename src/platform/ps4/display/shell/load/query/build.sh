#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../../../.." && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
shell_pid=${WINSHIPPING_EXPECTED_SHELL_PID:?Set WINSHIPPING_EXPECTED_SHELL_PID to current SceShellUI PID}
rx_start=${WINSHIPPING_EXPECTED_MODULE_RX_START:?Set WINSHIPPING_EXPECTED_MODULE_RX_START to current PRX RX map start}
rx_end=${WINSHIPPING_EXPECTED_MODULE_RX_END:?Set WINSHIPPING_EXPECTED_MODULE_RX_END to current PRX RX map end}
output_dir=${PS4_SHELL_QUERY_OUTPUT_DIR:-$repo_root/build/ps4-shell-query}

if [[ ! $shell_pid =~ ^[1-9][0-9]*$ || ${#shell_pid} -gt 10 ]] || (( shell_pid > 2147483647 )); then
    printf 'ShellUI PID must be a positive 32-bit decimal number\n' >&2
    exit 1
fi
if [[ ! $rx_start =~ ^0x[[:xdigit:]]+$ || ! $rx_end =~ ^0x[[:xdigit:]]+$ ]] || (( rx_start < 0x10000 || rx_end <= rx_start )); then
    printf 'Expected PRX RX range must be increasing hex addresses\n' >&2
    exit 1
fi
if [[ ! -f $payload_sdk/linker.x ]]; then
    printf 'Missing PS4 payload linker script: %s\n' "$payload_sdk/linker.x" >&2
    exit 1
fi

mkdir -p -- "$output_dir"
common_flags=(-std=c11 -O2 -fPIC -fpie -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -fno-tree-vectorize -mno-sse -mno-avx -mstackrealign -march=btver2 -m64 -mabi=sysv -Wall -Wextra -Werror)
cc "${common_flags[@]}" -DWINSHIPPING_EXPECTED_SHELL_PID="$shell_pid" -DWINSHIPPING_EXPECTED_MODULE_RX_START="$rx_start" -DWINSHIPPING_EXPECTED_MODULE_RX_END="$rx_end" -c "$source_dir/ShellModuleQuery.c" -o "$output_dir/ShellModuleQuery.o"
ld -pie --no-dynamic-linker -e _start -T "$payload_sdk/linker.x" -o "$output_dir/ShellModuleQuery.elf" "$output_dir/ShellModuleQuery.o"
if readelf -r "$output_dir/ShellModuleQuery.elf" | grep -E 'R_X86_64_' | grep -Ev 'R_X86_64_RELATIVE([[:space:]]|$)'; then
    printf 'ShellUI module query has unsupported relocations\n' >&2
    exit 1
fi
if [[ -n $(nm -u "$output_dir/ShellModuleQuery.elf") ]]; then
    printf 'ShellUI module query has unresolved imports\n' >&2
    exit 1
fi
if readelf -d "$output_dir/ShellModuleQuery.elf" 2>/dev/null | grep -q '(NEEDED)'; then
    printf 'ShellUI module query has dynamic dependencies\n' >&2
    exit 1
fi
if objdump -d "$output_dir/ShellModuleQuery.elf" | grep -Eiq '\b(v?movaps|v?movdqa|v?movups)\b'; then
    printf 'ShellUI module query contains a SIMD memory instruction\n' >&2
    exit 1
fi
python3 - "$output_dir/ShellModuleQuery.elf" <<'PY'
import subprocess
import sys

program = subprocess.check_output(['readelf', '-lW', sys.argv[1]], text=True)
segments = []
for line in program.splitlines():
    fields = line.split()
    if fields and fields[0] == 'LOAD':
        segments.append((int(fields[4], 16), int(fields[5], 16)))
if not segments or any(memory < file or memory - file > 16384 for file, memory in segments):
    raise SystemExit('ShellUI module query exceeds the 16 KiB per-segment BSS budget')
PY
printf 'PS4 ShellUI module-query ELF: %s\n' "$output_dir/ShellModuleQuery.elf"
