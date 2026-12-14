#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../" && pwd)
output_dir=$repo_root/build/ps4-ingame-link-check

PS4_NATIVE_SNAPSHOT_OUTPUT_DIR="$output_dir" PS4_NATIVE_SNAPSHOT_ARTIFACT_NAME=IngameLinkCheck "$source_dir/build.sh"

elf=$output_dir/IngameLinkCheck.elf
for symbol in plugin_load plugin_unload g_pluginName g_pluginDesc g_pluginAuth g_pluginVersion winshipping_ps4_integrated_gnm_submit winshipping_ps4_passive_videoout_register winshipping_ps4_passive_videoout_unregister winshipping_ps4_passive_videoout_close; do
    if ! readelf --dyn-syms -W "$elf" | awk -v symbol="$symbol" '$5 == "GLOBAL" && $6 == "DEFAULT" && $8 == symbol { found = 1 } END { exit !found }'; then
        printf 'In-game link check missing dynamic symbol: %s\n' "$symbol" >&2
        exit 1
    fi
done

symbols=$output_dir/IngameLinkCheck.symbols.txt
nm -C "$elf" > "$symbols"
for symbol in prepareNativeIntegratedGnmCallback pollNativeIntegratedGnmTerminalObservation prepareNativePassiveVideoOutCallbacks GnmResourceOwner::GnmResourceOwner submitIntegratedGnm makeNativeGnmMemoryOps makeNativeGnmPublishOps makeNativeGnmSubmitReadOps installOneShotRelro installNativeOneShotRelro makeNativeIngameImportInstallOps NativeIngameImportActivation::installOnce observePassiveVideoOutRegister; do
    if ! grep -Fq "$symbol(" "$symbols"; then
        printf 'In-game link check missing retained native function: %s\n' "$symbol" >&2
        exit 1
    fi
done

if readelf -Ws "$elf" | grep -Eq 'Detour_|winshipping_scene_send_once'; then
    printf 'In-game link check contains a retired hook or bridge symbol.\n' >&2
    exit 1
fi

printf 'Offline PS4 in-game composition link check passed: %s\n' "$output_dir/IngameLinkCheck.prx"
