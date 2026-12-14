#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../.." && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
source_pid=${WINSHIPPING_EXPECTED_SOURCE_PID:?Set WINSHIPPING_EXPECTED_SOURCE_PID to the inspected ScePartyDaemon PID}
action=${WINSHIPPING_GAME_CONTROL_ACTION:?Set WINSHIPPING_GAME_CONTROL_ACTION to probe, start, or stop}
output_dir=${PS4_GAME_CONTROL_OUTPUT_DIR:-$repo_root/build/ps4-game-control}

if [[ ! $source_pid =~ ^[1-9][0-9]*$ || ${#source_pid} -gt 10 ]] || (( source_pid > 2147483647 )); then
    printf 'ScePartyDaemon PID must be a positive 32-bit decimal number\n' >&2
    exit 1
fi
case "$action" in
    probe) action_number=0 ;;
    start) action_number=1 ;;
    stop) action_number=2 ;;
    *) printf 'Action must be probe, start, or stop\n' >&2; exit 1 ;;
esac
if [[ ! -f $payload_sdk/linker.x ]]; then
    printf 'Missing PS4 payload linker script: %s\n' "$payload_sdk/linker.x" >&2
    exit 1
fi

mkdir -p -- "$output_dir"
common_flags=(-std=c11 -O2 -fPIC -fpie -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -fno-tree-vectorize -mno-sse -mno-avx -mstackrealign -march=btver2 -m64 -mabi=sysv -Wall -Wextra -Werror)
cc "${common_flags[@]}" -DWINSHIPPING_EXPECTED_SOURCE_PID="$source_pid" -DWINSHIPPING_GAME_CONTROL_ACTION="$action_number" -c "$source_dir/GameControl.c" -o "$output_dir/GameControl.o"
ld -pie --no-dynamic-linker -e _start -T "$payload_sdk/linker.x" -o "$output_dir/GameControl.elf" "$output_dir/GameControl.o"
if readelf -r "$output_dir/GameControl.elf" | grep -E 'R_X86_64_' | grep -Ev 'R_X86_64_RELATIVE([[:space:]]|$)'; then
    printf 'Game-control ELF contains unsupported relocations\n' >&2
    exit 1
fi
if [[ -n $(nm -u "$output_dir/GameControl.elf") ]]; then
    printf 'Game-control ELF contains unresolved imports\n' >&2
    exit 1
fi
if readelf -d "$output_dir/GameControl.elf" 2>/dev/null | grep -q '(NEEDED)'; then
    printf 'Game-control ELF contains dynamic dependencies\n' >&2
    exit 1
fi
if objdump -d "$output_dir/GameControl.elf" | grep -Eiq '\b(v?movaps|v?movdqa|v?movups)\b'; then
    printf 'Game-control ELF contains a SIMD memory instruction\n' >&2
    exit 1
fi
python3 - "$output_dir/GameControl.elf" <<'PY'
import subprocess
import sys

program = subprocess.check_output(['readelf', '-lW', sys.argv[1]], text=True)
segments = []
for line in program.splitlines():
    fields = line.split()
    if fields and fields[0] == 'LOAD': segments.append((int(fields[4], 16), int(fields[5], 16)))
if not segments or any(memory < file or memory - file > 16384 for file, memory in segments): raise SystemExit('Game-control ELF exceeds the 16 KiB per-segment BSS budget')
PY
printf '%s\n' "$output_dir/GameControl.elf"
