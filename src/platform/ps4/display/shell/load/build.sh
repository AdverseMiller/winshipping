#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../../.." && pwd)
payload_sdk=${PS4_PAYLOAD_SDK:?Set PS4_PAYLOAD_SDK to ps4-payload-sdk/libPS4}
action=${WINSHIPPING_SHELL_ACTION:-load}
output_dir=${PS4_SHELL_LOAD_OUTPUT_DIR:-$repo_root/build/ps4-shell-load}

if [[ ! -f $payload_sdk/linker.x ]]; then
    printf 'Missing PS4 payload linker script: %s\n' "$payload_sdk/linker.x" >&2
    exit 1
fi

mkdir -p -- "$output_dir"
action_flags=()
case "$action" in
    load)
        prx_name=${WINSHIPPING_SHELL_PRX_NAME:?Set WINSHIPPING_SHELL_PRX_NAME to a unique staged PRX basename}
        if [[ ! $prx_name =~ ^[A-Za-z0-9][A-Za-z0-9._-]*\.prx$ || ${#prx_name} -gt 80 ]]; then
            printf 'ShellUI PRX basename must be a short .prx name without directories\n' >&2
            exit 1
        fi
        action_flags=(-DWINSHIPPING_SHELL_ACTION=6 "-DWINSHIPPING_SHELL_PRX_PATH=\"/Temp/$prx_name\"")
        artifact=ShellLoadPayloader.elf
        ;;
    unload)
        module_handle=${WINSHIPPING_EXPECTED_MODULE_HANDLE:?Set WINSHIPPING_EXPECTED_MODULE_HANDLE to the successful inert PRX load handle}
        if [[ ! $module_handle =~ ^[1-9][0-9]*$ || ${#module_handle} -gt 10 ]]; then
            printf 'Inert PRX module handle must be a positive decimal number\n' >&2
            exit 1
        fi
        action_flags=(-DWINSHIPPING_SHELL_ACTION=7 "-DWINSHIPPING_EXPECTED_MODULE_HANDLE=$module_handle")
        artifact=ShellUnloadPayloader.elf
        ;;
    *)
        printf 'WINSHIPPING_SHELL_ACTION must be load or unload\n' >&2
        exit 1
        ;;
esac
common_flags=(-std=c11 -O2 -fPIC -fpie -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -fno-tree-vectorize -mno-sse -mno-avx -mstackrealign -march=btver2 -m64 -mabi=sysv -Wall -Wextra -Werror)
cc "${common_flags[@]}" "${action_flags[@]}" -c "$source_dir/ShellLoadPayloader.c" -o "$output_dir/ShellLoadPayloader.o"
cc "${common_flags[@]}" -c "$source_dir/ShellLoadPolicy.c" -o "$output_dir/ShellLoadPolicy.o"
ld -pie --no-dynamic-linker -e _start -T "$payload_sdk/linker.x" -o "$output_dir/$artifact" "$output_dir/ShellLoadPayloader.o" "$output_dir/ShellLoadPolicy.o"
if readelf -r "$output_dir/$artifact" | grep -E 'R_X86_64_' | grep -Ev 'R_X86_64_RELATIVE([[:space:]]|$)'; then
    printf 'ShellUI load ELF has unsupported relocations\n' >&2
    exit 1
fi
if [[ -n $(nm -u "$output_dir/$artifact") ]]; then
    printf 'ShellUI load ELF has unresolved imports\n' >&2
    exit 1
fi
if readelf -d "$output_dir/$artifact" 2>/dev/null | grep -q '(NEEDED)'; then
    printf 'ShellUI load ELF has dynamic dependencies\n' >&2
    exit 1
fi
if objdump -d "$output_dir/$artifact" | grep -Eiq '\b(v?movaps|v?movdqa|v?movups)\b'; then
    printf 'ShellUI payload contains an aligned SIMD instruction despite disabled SSE\n' >&2
    exit 1
fi
python3 - "$output_dir/$artifact" <<'PY'
import re
import subprocess
import sys

program = subprocess.check_output(['readelf', '-lW', sys.argv[1]], text=True)
segments = []
for line in program.splitlines():
    fields = line.split()
    if fields and fields[0] == 'LOAD':
        segments.append((int(fields[4], 16), int(fields[5], 16)))
if not segments or any(memory < file or memory - file > 16384 for file, memory in segments):
    raise SystemExit('ShellUI load ELF exceeds the 16 KiB per-segment BSS budget')
PY
printf 'PS4 ShellUI independent %s ELF: %s\n' "$action" "$output_dir/$artifact"
