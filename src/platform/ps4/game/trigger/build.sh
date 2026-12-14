#!/usr/bin/env bash
set -euo pipefail

printf 'The ps4debug game trigger is retired. It targeted the old ShellUI bridge and must not produce a deployable ELF. Use the offline single-PRX activation design instead.\n' >&2
exit 1
