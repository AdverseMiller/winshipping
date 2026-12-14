#!/bin/sh
set -eu

project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
library="$project_dir/build/libwinshipping-agent.so"
stage_dir="/tmp/winshipping-agent-$(id -u)"
if [ ! -f "$library" ]; then echo "build/libwinshipping-agent.so is missing; run make linux" >&2; exit 1; fi
if [ -L "$stage_dir" ]; then echo "agent stage directory must not be a symlink" >&2; exit 1; fi
if [ ! -d "$stage_dir" ]; then mkdir -m 0755 "$stage_dir"; fi
if [ "$(stat -c %u "$stage_dir")" != "$(id -u)" ]; then echo "agent stage directory has the wrong owner" >&2; exit 1; fi
chmod 0755 "$stage_dir"
temporary=$(mktemp "$stage_dir/.libwinshipping-agent.XXXXXX")
trap 'rm -f "$temporary"' EXIT HUP INT TERM
cp "$library" "$temporary"
chmod 0644 "$temporary"
mv -f "$temporary" "$stage_dir/libwinshipping-agent.so"
trap - EXIT HUP INT TERM
printf '%s\n' "$stage_dir/libwinshipping-agent.so"
