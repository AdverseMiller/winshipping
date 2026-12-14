#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../../.." && pwd)
if (( $# != 0 )); then
    printf 'Usage: %s\n' "$0" >&2
    exit 1
fi
output_dir=${WS_MENU_CLEANUP_OUTPUT_DIR:-$repo_root/build/ps4-shell-menu-cleanup}

mkdir -p -- "$output_dir"
clang -std=c11 -O2 -Wall -Wextra -Werror -fPIC -ffreestanding -fno-stack-protector -fno-builtin -fno-asynchronous-unwind-tables -fcf-protection=none -fno-tree-vectorize -mno-sse -mno-avx -mstackrealign -c "$source_dir/ShellMenuCleanup.c" -o "$output_dir/ShellMenuCleanup.o"
ld.lld -shared -nostdlib -Bsymbolic --entry=_start --build-id=none -T "$source_dir/injected.ld" -z max-page-size=0x1000 "$output_dir/ShellMenuCleanup.o" -o "$output_dir/ShellMenuCleanup.elf"
if readelf -rW "$output_dir/ShellMenuCleanup.elf" | grep -q 'R_X86_64_'; then
    printf 'Cleanup ELF contains relocations\n' >&2
    exit 1
fi
if [[ -n $(nm -u "$output_dir/ShellMenuCleanup.elf") ]]; then
    printf 'Cleanup ELF contains unresolved symbols\n' >&2
    exit 1
fi
if objdump -d "$output_dir/ShellMenuCleanup.elf" | grep -Eiq '\b(v?movaps|v?movdqa|v?movups)\b'; then
    printf 'Cleanup ELF contains SIMD instructions\n' >&2
    exit 1
fi
printf 'dynamic ShellUI menu cleanup: %s\n' "$output_dir/ShellMenuCleanup.elf"
