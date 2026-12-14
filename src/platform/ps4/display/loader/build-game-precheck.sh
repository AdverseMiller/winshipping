#!/usr/bin/env bash
set -euo pipefail

printf 'GamePrecheck is retired after a kernel fault and subsequent target crash. No override builds a deployable ELF.\n' >&2
exit 1
