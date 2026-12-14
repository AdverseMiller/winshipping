#!/usr/bin/env bash
set -euo pipefail

probe_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
module_file="$probe_dir/winshipping_call_bp.ko"

run_root() {
    if (( EUID == 0 )); then "$@"; return; fi
    if [[ -x /bin/csu ]]; then /bin/csu "$@"; return; fi
    if command -v sudo >/dev/null 2>&1; then sudo "$@"; return; fi
    printf 'root access required: run this command as root or install sudo\n' >&2
    return 1
}

build_probe() {
    make -C "/lib/modules/$(uname -r)/build" M="$probe_dir" LLVM=1 modules
    cc -O2 -Wall -Wextra -Werror -fcf-protection=none -fno-pie -no-pie "$probe_dir/DummyTarget.c" -o "$probe_dir/dummy-target"
    cc -O2 -Wall -Wextra -Werror "$probe_dir/ProbeCli.c" -o "$probe_dir/probe-cli"
}

load_probe() {
    local kernel_release module_version add_address cancel_address

    kernel_release="$(uname -r)"
    module_version="$(modinfo -F vermagic "$module_file")"
    if [[ "$module_version" != "$kernel_release "* ]]; then
        printf 'module kernel mismatch: running %s, module %s\n' "$kernel_release" "$module_version" >&2
        return 1
    fi
    add_address="$(run_root /usr/bin/awk '$3=="task_work_add" {print "0x" $1; exit}' /proc/kallsyms)"
    cancel_address="$(run_root /usr/bin/awk '$3=="task_work_cancel" {print "0x" $1; exit}' /proc/kallsyms)"
    if [[ ! "$add_address" =~ ^0x[0-9a-f]{16}$ || ! "$cancel_address" =~ ^0x[0-9a-f]{16}$ ]]; then
        printf 'task_work symbols unavailable in /proc/kallsyms\n' >&2
        return 1
    fi
    run_root /usr/bin/env insmod "$module_file" "task_work_add_address=$add_address" "task_work_cancel_address=$cancel_address"
}

unload_probe() {
    if lsmod | /usr/bin/awk '$1=="winshipping_call_bp" {found=1} END {exit !found}'; then
        run_root /usr/bin/env rmmod winshipping_call_bp
    fi
}

run_probe() {
    if (( $# == 0 )); then
        printf 'usage: %s run COMMAND [ARG ...]\n' "$0" >&2
        return 2
    fi
    if ! lsmod | /usr/bin/awk '$1=="winshipping_call_bp" {found=1} END {exit !found}'; then
        load_probe
        trap 'call_status=$?; unload_probe || call_status=1; exit "$call_status"' EXIT
    fi
    "$@"
}

case "${1:-}" in
    build) build_probe ;;
    load) load_probe ;;
    unload) unload_probe ;;
    reload) unload_probe; build_probe; load_probe ;;
    run) shift; run_probe "$@" ;;
    *) printf 'usage: %s {build|load|unload|reload|run COMMAND [ARG ...]}\n' "$0" >&2; exit 2 ;;
esac
