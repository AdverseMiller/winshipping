#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
WINSHIPPING_SHELL_ACTION=unload "$source_dir/build.sh"
