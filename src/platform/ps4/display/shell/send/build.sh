#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../../.." && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
source_pid=${WINSHIPPING_EXPECTED_SOURCE_PID:?Set WINSHIPPING_EXPECTED_SOURCE_PID to the current ScePartyDaemon PID}
shell_pid=${WINSHIPPING_EXPECTED_SHELL_PID:?Set WINSHIPPING_EXPECTED_SHELL_PID to the current SceShellUI PID}
output_dir=${PS4_SHELL_SEND_OUTPUT_DIR:-$repo_root/build/ps4-shell-send}

if [[ ! $source_pid =~ ^[1-9][0-9]*$ || ! $shell_pid =~ ^[1-9][0-9]*$ || ${#source_pid} -gt 10 || ${#shell_pid} -gt 10 ]] || (( source_pid > 2147483647 || shell_pid > 2147483647 )); then
    printf 'Expected PIDs must be positive 32-bit decimal numbers\n' >&2
    exit 1
fi
if [[ ! -f $payload_sdk/linker.x ]]; then
    printf 'Missing PS4 payload linker script: %s\n' "$payload_sdk/linker.x" >&2
    exit 1
fi

mkdir -p -- "$output_dir"
common_flags=(-std=c11 -O2 -fPIC -fpie -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -fno-tree-vectorize -mno-sse -mno-avx -mstackrealign -march=btver2 -m64 -mabi=sysv -Wall -Wextra -Werror)
cc "${common_flags[@]}" -DWINSHIPPING_EXPECTED_SOURCE_PID="$source_pid" -DWINSHIPPING_EXPECTED_SHELL_PID="$shell_pid" -c "$source_dir/ShellFrameSenderPayloader.c" -o "$output_dir/ShellFrameSenderPayloader.o"
cc "${common_flags[@]}" -c "$source_dir/FramePattern.c" -o "$output_dir/FramePattern.o"
cc "${common_flags[@]}" -c "$source_dir/../load/ShellLoadPolicy.c" -o "$output_dir/ShellLoadPolicy.o"
ld -pie --no-dynamic-linker -e _start -T "$payload_sdk/linker.x" -o "$output_dir/ShellFrameSenderPayloader.elf" "$output_dir/ShellFrameSenderPayloader.o" "$output_dir/FramePattern.o" "$output_dir/ShellLoadPolicy.o"
if readelf -r "$output_dir/ShellFrameSenderPayloader.elf" | grep -E 'R_X86_64_' | grep -Ev 'R_X86_64_RELATIVE([[:space:]]|$)'; then
    printf 'ShellUI frame sender has unsupported relocations\n' >&2
    exit 1
fi
if [[ -n $(nm -u "$output_dir/ShellFrameSenderPayloader.elf") ]]; then
    printf 'ShellUI frame sender has unresolved imports\n' >&2
    exit 1
fi
if readelf -d "$output_dir/ShellFrameSenderPayloader.elf" 2>/dev/null | grep -q '(NEEDED)'; then
    printf 'ShellUI frame sender has dynamic dependencies\n' >&2
    exit 1
fi
if objdump -d "$output_dir/ShellFrameSenderPayloader.elf" | grep -Eiq '\b(v?movaps|v?movdqa|v?movups)\b'; then
    printf 'ShellUI frame sender contains a SIMD memory instruction\n' >&2
    exit 1
fi
python3 - "$output_dir/ShellFrameSenderPayloader.elf" <<'PY'
import subprocess
import sys

program = subprocess.check_output(['readelf', '-lW', sys.argv[1]], text=True)
segments = []
for line in program.splitlines():
    fields = line.split()
    if fields and fields[0] == 'LOAD':
        segments.append((int(fields[4], 16), int(fields[5], 16)))
if not segments or any(memory < file or memory - file > 16384 for file, memory in segments):
    raise SystemExit('ShellUI frame sender exceeds the 16 KiB per-segment BSS budget')
PY
printf 'PS4 ShellUI bounded frame sender ELF: %s\n' "$output_dir/ShellFrameSenderPayloader.elf"
