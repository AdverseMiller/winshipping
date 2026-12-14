#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../" && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the extracted OpenOrbis v0.5.4 release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to a built GoldHEN_Plugins_SDK checkout}
early_pixel=${PS4_EARLY_PIXEL:-0}
production=${PS4_PRODUCTION:-1}
shell_producer=${PS4_SHELL_PRODUCER:-0}
module_addr_probe=${PS4_EARLY_MODULE_ADDR_PROBE:-0}
neo_observed=${PS4_EARLY_NEO_OBSERVED:-0}
neo_burst=${PS4_EARLY_NEO_BURST:-0}
neo_menu=${PS4_EARLY_NEO_MENU:-0}
if [[ $production != 0 && $production != 1 ]] || [[ $early_pixel == 1 && $production == 0 ]]; then
    printf 'PS4_PRODUCTION must be 0 or 1 and cannot be 0 for an early-display diagnostic.\n' >&2
    exit 1
fi
if [[ $shell_producer != 0 && $shell_producer != 1 ]] || [[ $shell_producer == 1 && ( $early_pixel != 0 || $production != 1 ) ]]; then
    printf 'PS4_SHELL_PRODUCER must be 0 or 1 and requires PS4_PRODUCTION=1 and PS4_EARLY_PIXEL=0.\n' >&2
    exit 1
fi
if [[ $module_addr_probe != 0 && $module_addr_probe != 1 ]] || [[ $module_addr_probe == 1 && $early_pixel != 1 ]]; then
    printf 'PS4_EARLY_MODULE_ADDR_PROBE must be 0 or 1 and requires PS4_EARLY_PIXEL=1.\n' >&2
    exit 1
fi
if [[ $neo_observed != 0 && $neo_observed != 1 ]] || [[ $neo_observed == 1 && $early_pixel != 1 ]]; then
    printf 'PS4_EARLY_NEO_OBSERVED must be 0 or 1 and requires PS4_EARLY_PIXEL=1.\n' >&2
    exit 1
fi
if [[ $neo_burst != 0 && $neo_burst != 1 ]] || [[ $neo_burst == 1 && $neo_observed != 1 ]]; then
    printf 'PS4_EARLY_NEO_BURST must be 0 or 1 and requires PS4_EARLY_NEO_OBSERVED=1.\n' >&2
    exit 1
fi
if [[ $neo_menu != 0 && $neo_menu != 1 ]] || [[ $neo_menu == 1 && ( $early_pixel != 1 || $neo_observed != 1 || $neo_burst != 1 ) ]]; then
    printf 'PS4_EARLY_NEO_MENU must be 0 or 1 and requires PS4_EARLY_PIXEL=1, PS4_EARLY_NEO_OBSERVED=1, and PS4_EARLY_NEO_BURST=1.\n' >&2
    exit 1
fi
if [[ $early_pixel == 1 ]]; then
    if [[ $neo_menu == 1 ]]; then
        output_dir=${PS4_NATIVE_SNAPSHOT_OUTPUT_DIR:-$repo_root/build/ps4-early-menu-test}
        artifact_name=${PS4_NATIVE_SNAPSHOT_ARTIFACT_NAME:-EarlyMenuDiagnostic}
    else
        output_dir=${PS4_NATIVE_SNAPSHOT_OUTPUT_DIR:-$repo_root/build/ps4-early-pixel-test}
        artifact_name=${PS4_NATIVE_SNAPSHOT_ARTIFACT_NAME:-EarlyPixelDiagnostic}
    fi
elif [[ $shell_producer == 1 ]]; then
    output_dir=${PS4_NATIVE_SNAPSHOT_OUTPUT_DIR:-$repo_root/build/ps4-shell-producer}
    artifact_name=${PS4_NATIVE_SNAPSHOT_ARTIFACT_NAME:-WinshippingShellProducer}
elif [[ $early_pixel == 0 && $production == 1 ]]; then
    output_dir=${PS4_NATIVE_SNAPSHOT_OUTPUT_DIR:-$repo_root/build/ps4-production}
    artifact_name=${PS4_NATIVE_SNAPSHOT_ARTIFACT_NAME:-Winshipping}
elif [[ $early_pixel == 0 ]]; then
    output_dir=${PS4_NATIVE_SNAPSHOT_OUTPUT_DIR:-$repo_root/build/ps4-native-snapshot-probe}
    artifact_name=${PS4_NATIVE_SNAPSHOT_ARTIFACT_NAME:-NativeSnapshotProbe}
else
    printf 'PS4_EARLY_PIXEL must be 0 or 1.\n' >&2
    exit 1
fi
if [[ $early_pixel == 0 && $production == 0 ]]; then python3 "$source_dir/verify-inert-startup.py" "$source_dir/EntryInert.cpp" "$source_dir/Entry.cpp"; fi

for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$toolchain/lib/libc++.a" "$toolchain/lib/libm.a" "$toolchain/lib/libSceLibcInternal.so" "$toolchain/lib/libScePad.so" "$toolchain/lib/libSceUserService.so" "$toolchain/lib/libSceNet.so" "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o"; do
    if [[ ! -f $required ]]; then
        printf 'Missing PS4 native snapshot build component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
python3 "$repo_root/src/platform/ps4/assets/build-item-icon-bundle.py" --source "$repo_root/assets/item-icons" --output "$output_dir/item-icons.bundle"
(cd "$output_dir" && objcopy -I binary -O elf64-x86-64 -B i386:x86-64 --rename-section .data=.rodata,alloc,load,readonly,data,contents item-icons.bundle item-icons-bundle.o)
shader_llc=${PS4_SHADER_LLC:-$(command -v llc || true)}
if [[ -z $shader_llc ]] || ! command -v "$shader_llc" >/dev/null 2>&1; then
    printf 'The PS4 shader build requires llc with AMDGPU support; set PS4_SHADER_LLC to its path.\n' >&2
    exit 1
fi
python3 "$repo_root/src/platform/ps4/display/ingame/build_shader.py" --output "$output_dir/osdrgba_code.h" --llc "$shader_llc"
sources=("$source_dir/Entry.cpp" "$source_dir/TargetGuard.cpp" "$source_dir/SceneComposer.cpp" "$source_dir/RuntimeSession.cpp" "$source_dir/RuntimeCapture.cpp" "$source_dir/RuntimeItems.cpp" "$source_dir/NativeRuntime.cpp" "$repo_root/src/platform/ps4/assets/EmbeddedItemIcons.cpp" "$repo_root/src/platform/ps4/display/Ps4OverlayBackend.cpp" "$repo_root/src/platform/ps4/input/NativePadRead.cpp" "$repo_root/src/platform/ps4/input/PadRead.cpp" "$repo_root/src/platform/ps4/input/PadSampleContinuity.cpp" "$repo_root/src/platform/ps4/input/PadInput.cpp" "$repo_root/src/platform/ps4/input/PadMenuSession.cpp" "$repo_root/src/platform/ps4/memory/NativeProcessMemory.cpp" "$repo_root/src/platform/ps4/memory/NativeKernelRead.cpp" "$repo_root/src/platform/ps4/WorldProbe.cpp" "$repo_root/src/platform/ps4/PlayerProbe.cpp" "$repo_root/src/platform/ps4/CameraProbe.cpp" "$repo_root/src/platform/ps4/PlayerPreview.cpp" "$repo_root/src/platform/ps4/PickupProbe.cpp" "$repo_root/src/platform/ps4/PickupPreview.cpp" "$repo_root/src/platform/ps4/transport/Frame.cpp" "$repo_root/src/platform/ps4/transport/RasterFrame.cpp" "$repo_root/src/overlay/Projection.cpp" "$repo_root/src/overlay/BoxFrame.cpp" "$repo_root/src/overlay/Color.cpp" "$repo_root/src/ui/UiDrawList.cpp" "$repo_root/src/ui/BitmapFont.cpp" "$repo_root/src/ui/ControlMenu.cpp" "$repo_root/src/ui/ColorPicker.cpp" "$repo_root/src/ui/ItemOverlay.cpp" "$repo_root/src/ui/ItemIconCatalog.cpp" "$repo_root/src/items/AmmoPickup.cpp" "$repo_root/src/items/ItemTracerProjection.cpp" "$repo_root/src/items/ItemKeywordWhitelist.cpp" "$repo_root/src/items/ItemBlacklist.cpp" "$repo_root/src/items/ItemRarityFilter.cpp" "$repo_root/src/world/VehicleTypes.cpp" "$repo_root/src/input/AimKey.cpp" "$repo_root/src/aim/AimFov.cpp" "$repo_root/src/app/MenuSettings.cpp" "$repo_root/src/app/MenuSettingsDefaults.cpp" "$repo_root/src/platform/ps4/ConfigPath.cpp" "$repo_root/src/math/Finite.cpp")
objects=()
objects+=("$output_dir/item-icons-bundle.o")
sources+=("$source_dir/RuntimePickupCache.cpp" "$source_dir/RuntimeActorCache.cpp" "$source_dir/RuntimeActorMarkers.cpp" "$source_dir/RuntimePresenterRegistration.cpp" "$source_dir/PlayerBoxSelection.cpp" "$source_dir/LatestFrameMailbox.cpp" "$source_dir/LoopbackFrameSink.cpp" "$source_dir/NativeLoopbackFrameSink.cpp" "$repo_root/src/platform/ps4/ipc/Stream.cpp" "$repo_root/src/platform/ps4/ipc/NativeLoopback.cpp")
sources+=("$source_dir/RuntimeFovCircle.cpp" "$source_dir/RuntimeDisplayGate.cpp" "$source_dir/ExecutableGuardCadence.cpp")
sources+=("$source_dir/ActorMarkers.cpp" "$repo_root/src/platform/ps4/ActorProbe.cpp" "$repo_root/src/platform/ps4/ActorPreview.cpp" "$repo_root/src/chests/ChestClassIdentity.cpp" "$repo_root/src/chests/ChestCard.cpp" "$repo_root/src/ui/WorldObjectOverlay.cpp")
sources+=("$repo_root/src/platform/ps4/display/ingame/ShaderBundle.cpp")
sources+=("$source_dir/FrameMailboxSink.cpp" "$repo_root/src/platform/ps4/display/ingame/FrameMailbox.cpp" "$repo_root/src/platform/ps4/display/ingame/FramePlanHandoff.cpp" "$repo_root/src/platform/ps4/display/ingame/CompositorPlan.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmDescriptors.cpp")
sources+=("$repo_root/src/platform/ps4/display/ingame/GnmFramePresenter.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmIntegratedOverlay.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmIntegratedPacket.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmIntegratedPlan.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmPm4.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmFlipTail.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmMemory.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmSlotRetirement.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmTerminalPacketMaterialization.cpp" "$repo_root/src/platform/ps4/display/ingame/GnmTerminalFenceTail.cpp")
if [[ $shell_producer == 1 ]]; then sources+=("$source_dir/EntryShellProducer.cpp"); fi
if [[ $early_pixel == 0 && $production == 1 && $shell_producer == 0 ]]; then sources+=("$source_dir/EntryProduction.cpp" "$source_dir/ProductionStartupPolicy.cpp" "$source_dir/EarlyMenuFrame.cpp"); fi
if [[ $early_pixel == 0 && $production == 0 ]]; then sources+=("$source_dir/EntryInert.cpp"); fi
if [[ $early_pixel == 1 ]]; then sources+=("$source_dir/EntryEarly.cpp" "$source_dir/EarlyMenuFrame.cpp" "$source_dir/EarlyColorProbe.cpp" "$source_dir/EarlyImportReadiness.cpp" "$source_dir/EarlyModuleInventory.cpp" "$source_dir/EarlyModuleInventoryNative.cpp"); fi
if [[ $module_addr_probe == 1 ]]; then sources+=("$source_dir/EarlyModuleAddressProbe.cpp" "$source_dir/EarlyModuleAddressProbeNative.cpp"); fi
# shellcheck source=src/platform/ps4/game/ingame-link-sources.sh
source "$source_dir/ingame-link-sources.sh"
ingame_link_flags=(-lSceGnmDriver -lSceVideoOut -u winshipping_ps4_integrated_gnm_submit -u winshipping_ps4_passive_videoout_register -u winshipping_ps4_passive_videoout_unregister -u winshipping_ps4_passive_videoout_close --export-dynamic-symbol=winshipping_ps4_integrated_gnm_submit --export-dynamic-symbol=winshipping_ps4_passive_videoout_register --export-dynamic-symbol=winshipping_ps4_passive_videoout_unregister --export-dynamic-symbol=winshipping_ps4_passive_videoout_close)
ingame_link_flags+=(-u winshipping_scene_stage_once -u winshipping_scene_activate_once --export-dynamic-symbol=winshipping_scene_stage_once --export-dynamic-symbol=winshipping_scene_activate_once)
if [[ $shell_producer == 1 ]]; then ingame_link_flags+=(-u winshipping_ps4_shell_producer_status --export-dynamic-symbol=winshipping_ps4_shell_producer_status); fi
if [[ $early_pixel == 0 && $production == 1 && $shell_producer == 0 ]]; then ingame_link_flags+=(-u winshipping_ps4_production_startup_status -u winshipping_ps4_production_fault_trace -u winshipping_ps4_production_pass_trace --export-dynamic-symbol=winshipping_ps4_production_startup_status --export-dynamic-symbol=winshipping_ps4_production_fault_trace --export-dynamic-symbol=winshipping_ps4_production_pass_trace); fi
if [[ $early_pixel == 1 ]]; then ingame_link_flags+=(-u winshipping_early_pixel_activate_once -u winshipping_ps4_early_module_inventory -u winshipping_ps4_first_surface_trace --export-dynamic-symbol=winshipping_early_pixel_activate_once --export-dynamic-symbol=winshipping_ps4_early_module_inventory --export-dynamic-symbol=winshipping_ps4_first_surface_trace); fi
if [[ $neo_burst == 1 ]]; then ingame_link_flags+=(-u winshipping_ps4_gnm_burst_trace --export-dynamic-symbol=winshipping_ps4_gnm_burst_trace); fi
if [[ $module_addr_probe == 1 ]]; then ingame_link_flags+=(-u winshipping_ps4_early_module_address_probe --export-dynamic-symbol=winshipping_ps4_early_module_address_probe); fi
for source in "${sources[@]}"; do
    object="$output_dir/$(basename -- "${source%.cpp}").o"
    entry_flags=()
    if [[ $source == "$source_dir/Entry.cpp" || $source == "$source_dir/EntryEarly.cpp" ]]; then entry_flags=(-mstackrealign); fi
    if [[ $early_pixel == 0 && $production == 0 && $source == "$source_dir/Entry.cpp" ]]; then entry_flags+=(-DWINSHIPPING_PS4_INERT=1); fi
    if [[ $shell_producer == 1 && $source == "$source_dir/Entry.cpp" ]]; then entry_flags+=(-DWINSHIPPING_PS4_SHELL_PRODUCER=1); fi
    if [[ $early_pixel == 1 && ( $source == "$source_dir/Entry.cpp" || $source == "$repo_root/src/platform/ps4/display/ingame/NativeIntegratedGnmCallback.cpp" ) ]]; then entry_flags+=(-DWINSHIPPING_PS4_EARLY_PIXEL=1); fi
    if [[ $neo_observed == 1 && $source == "$source_dir/Entry.cpp" ]]; then entry_flags+=(-DWINSHIPPING_PS4_EARLY_NEO_OBSERVED=1); fi
    if [[ $neo_burst == 1 && $source == "$source_dir/Entry.cpp" ]]; then entry_flags+=(-DWINSHIPPING_PS4_EARLY_NEO_BURST=1); fi
    if [[ $neo_menu == 1 && $source == "$source_dir/Entry.cpp" ]]; then entry_flags+=(-DWINSHIPPING_PS4_EARLY_NEO_MENU=1); fi
    if [[ $module_addr_probe == 1 && $source == "$source_dir/EntryEarly.cpp" ]]; then entry_flags+=(-DWINSHIPPING_PS4_EARLY_MODULE_ADDR_PROBE=1); fi
    clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -fPIC -ffreestanding -fexceptions -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -ffunction-sections -fdata-sections -nostdinc++ -isysroot "$toolchain" -isystem "$toolchain/include" -isystem "$toolchain/include/c++/v1" -I"$goldhen_sdk/include" -I"$repo_root/src" -I"$output_dir" "${entry_flags[@]}" -c "$source" -o "$object"
    objects+=("$object")
done

integrated_link_flags=(-u winshipping_runtime_configure_integrated -u winshipping_runtime_prepare_integrated -u winshipping_runtime_mark_integrated_submit -u winshipping_runtime_cancel_integrated -u winshipping_runtime_retire_integrated -u winshipping_runtime_ingame_metrics --export-dynamic-symbol=winshipping_runtime_configure_integrated --export-dynamic-symbol=winshipping_runtime_prepare_integrated --export-dynamic-symbol=winshipping_runtime_mark_integrated_submit --export-dynamic-symbol=winshipping_runtime_cancel_integrated --export-dynamic-symbol=winshipping_runtime_retire_integrated --export-dynamic-symbol=winshipping_runtime_ingame_metrics)
integrated_link_flags+=(-u winshipping_ps4_runtime_worker_telemetry --export-dynamic-symbol=winshipping_ps4_runtime_worker_telemetry)
ld.lld "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/build/GoldHEN.o" "$goldhen_sdk/build/Syscall.o" "${objects[@]}" -o "$output_dir/$artifact_name.elf" -m elf_x86_64 -pie -e _init --no-gc-sections -u winshipping_snapshot_probe_run -u winshipping_pad_probe_run -u winshipping_scene_probe_run -u winshipping_runtime_start -u winshipping_runtime_configure_loopback -u winshipping_runtime_configure_ingame "${integrated_link_flags[@]}" -u winshipping_runtime_stop -u winshipping_ps4_shader_bundle -u plugin_load -u plugin_unload -u g_pluginName -u g_pluginDesc -u g_pluginAuth -u g_pluginVersion --export-dynamic-symbol=winshipping_snapshot_probe_run --export-dynamic-symbol=winshipping_pad_probe_run --export-dynamic-symbol=winshipping_scene_probe_run --export-dynamic-symbol=winshipping_runtime_start --export-dynamic-symbol=winshipping_runtime_configure_loopback --export-dynamic-symbol=winshipping_runtime_configure_ingame --export-dynamic-symbol=winshipping_runtime_stop --export-dynamic-symbol=winshipping_ps4_shader_bundle --export-dynamic-symbol=plugin_load --export-dynamic-symbol=plugin_unload --export-dynamic-symbol=g_pluginName --export-dynamic-symbol=g_pluginDesc --export-dynamic-symbol=g_pluginAuth --export-dynamic-symbol=g_pluginVersion --script "$toolchain/link.x" --eh-frame-hdr -L"$toolchain/lib" -lc++ -lc -lm -lSceLibcInternal -lkernel -lSceSysmodule -lScePad -lSceUserService -lSceNet "${ingame_link_flags[@]}"
if [[ $early_pixel == 1 ]]; then python3 "$source_dir/verify-early-startup.py" "$output_dir/$artifact_name.elf"; elif [[ $shell_producer == 1 ]]; then python3 "$source_dir/verify-shell-producer.py" "$output_dir/$artifact_name.elf"; elif [[ $production == 1 ]]; then python3 "$source_dir/verify-production-startup.py" "$output_dir/$artifact_name.elf"; else python3 "$source_dir/verify-inert-startup.py" "$source_dir/EntryInert.cpp" "$source_dir/Entry.cpp" "$output_dir/$artifact_name.elf"; fi
symbol_table="$output_dir/$artifact_name.symbols"
readelf -Ws "$output_dir/$artifact_name.elf" > "$symbol_table"
if grep -Eq 'Detour_|winshipping_scene_send_once' "$symbol_table"; then
    printf 'The PS4 PRX unexpectedly contains a retired hook or bridge symbol.\n' >&2
    exit 1
fi
required_symbols=(plugin_load plugin_unload g_pluginName winshipping_scene_stage_once winshipping_scene_activate_once winshipping_ps4_integrated_gnm_submit winshipping_ps4_passive_videoout_register winshipping_ps4_passive_videoout_unregister winshipping_ps4_passive_videoout_close)
if [[ $shell_producer == 1 ]]; then required_symbols+=(winshipping_ps4_shell_producer_status); fi
if [[ $early_pixel == 0 && $production == 1 && $shell_producer == 0 ]]; then required_symbols+=(winshipping_ps4_production_startup_status winshipping_ps4_production_fault_trace winshipping_ps4_production_pass_trace); fi
if [[ $early_pixel == 1 ]]; then required_symbols+=(winshipping_early_pixel_activate_once winshipping_ps4_early_module_inventory); fi
if [[ $neo_burst == 1 ]]; then required_symbols+=(winshipping_ps4_gnm_burst_trace); fi
if [[ $module_addr_probe == 1 ]]; then required_symbols+=(winshipping_ps4_early_module_address_probe); fi
for symbol in "${required_symbols[@]}"; do
    if ! readelf --dyn-syms -W "$output_dir/$artifact_name.elf" | awk -v symbol="$symbol" '$5 == "GLOBAL" && $6 == "DEFAULT" && $8 == symbol { found = 1 } END { exit !found }'; then
        printf 'The PS4 PRX is missing a required dynamic export: %s\n' "$symbol" >&2
        exit 1
    fi
done
demangled_symbols="$output_dir/$artifact_name.demangled-symbols"
nm -C "$output_dir/$artifact_name.elf" > "$demangled_symbols"
for symbol in prepareNativeIntegratedGnmCallback pollNativeIntegratedGnmTerminalObservation prepareNativePassiveVideoOutCallbacks GnmResourceOwner::GnmResourceOwner submitIntegratedGnm makeNativeGnmMemoryOps makeNativeGnmPublishOps makeNativeGnmSubmitReadOps installOneShotRelro installNativeOneShotRelro makeNativeIngameImportInstallOps NativeIngameImportActivation::installOnce observePassiveVideoOutRegister NativeIngameConsumerSourceAdapter::create; do
    if ! grep -Fq "$symbol(" "$demangled_symbols"; then
        printf 'The PS4 PRX is missing retained opt-in code: %s\n' "$symbol" >&2
        exit 1
    fi
done
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/$artifact_name.elf" -out="$output_dir/$artifact_name.oelf" -lib="$output_dir/$artifact_name.prx" --paid 0x3800000000000011
if [[ $early_pixel == 1 ]]; then build_kind='early-pixel diagnostic'; elif [[ $shell_producer == 1 ]]; then build_kind='ShellUI loopback producer'; elif [[ $production == 1 ]]; then build_kind='production overlay'; else build_kind='inert native snapshot'; fi
printf 'PS4 %s PRX: %s\n' "$build_kind" "$output_dir/$artifact_name.prx"
