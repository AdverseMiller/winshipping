#!/usr/bin/env bash
set -euo pipefail

printf 'The ShellUI manual delegate trigger is retired after the ShellUI startup crash. The current PRX has no delegate entry point.\n' >&2
exit 1
