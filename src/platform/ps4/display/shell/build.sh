#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$source_dir/../../../../.." && pwd)
toolchain=${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to an extracted OpenOrbis release}
goldhen_sdk=${GOLDHEN_SDK:?Set GOLDHEN_SDK to the built GoldHEN Plugins SDK}
menu_mode=${WINSHIPPING_SHELL_MENU_MODE:-0}
wire_version=${WINSHIPPING_SHELL_WIRE_VERSION:-8}
if [[ $wire_version != 6 && $wire_version != 7 && $wire_version != 8 ]]; then
    printf 'WINSHIPPING_SHELL_WIRE_VERSION must be 6 or 7\n' >&2
    exit 1
fi
if [[ $menu_mode != 0 && $menu_mode != 1 ]]; then
    printf 'WINSHIPPING_SHELL_MENU_MODE must be 0 or 1\n' >&2
    exit 1
fi
frame_pool=${WINSHIPPING_SHELL_FRAME_POOL:-0}
if [[ $frame_pool != 0 && $frame_pool != 1 ]]; then
    printf 'WINSHIPPING_SHELL_FRAME_POOL must be 0 or 1\n' >&2
    exit 1
fi
if [[ $frame_pool == 1 && $menu_mode != 1 ]]; then
    printf 'WINSHIPPING_SHELL_FRAME_POOL requires the ShellUI menu\n' >&2
    exit 1
fi
texture_diag=${WINSHIPPING_SHELL_TEXTURE_DIAG:-0}
if [[ $texture_diag != 0 && $texture_diag != 1 ]]; then
    printf 'WINSHIPPING_SHELL_TEXTURE_DIAG must be 0 or 1\n' >&2
    exit 1
fi
if [[ $texture_diag == 1 && $menu_mode == 1 ]]; then
    printf 'WINSHIPPING_SHELL_TEXTURE_DIAG cannot be combined with the production menu\n' >&2
    exit 1
fi
output_dir=${PS4_SHELL_PROBE_OUTPUT_DIR:-$repo_root/build/ps4-shellui-probe}
artifact_basename=ShellUiProbe
if [[ $menu_mode == 1 ]]; then
    output_dir=${PS4_SHELL_MENU_OUTPUT_DIR:-$repo_root/build/ps4-shell-menu}
    artifact_basename=WinshippingShellMenu
fi
if [[ $texture_diag == 1 ]]; then
    output_dir=${PS4_SHELL_TEXTURE_DIAG_OUTPUT_DIR:-$repo_root/build/ps4-shell-texture-diag}
    artifact_basename=ShellTextureDiag
fi
retained_experiment=${PS4_SHELL_RETAINED_TEXTURE_EXPERIMENT:-$menu_mode}
first_load_bitmap=${PS4_SHELL_FIRST_LOAD_BITMAP:-0}
auto_test=${WINSHIPPING_SHELL_AUTO_TEST:-$(( menu_mode || texture_diag ))}
auto_receiver=${WINSHIPPING_SHELL_AUTO_RECEIVER:-0}
short_protect=${WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT:-0}
ps4debug_protect=${WINSHIPPING_SHELL_PS4DEBUG_PROTECT:-$(( menu_mode || texture_diag ))}

if [[ $retained_experiment != 0 && $retained_experiment != 1 ]]; then
    printf 'PS4_SHELL_RETAINED_TEXTURE_EXPERIMENT must be 0 or 1\n' >&2
    exit 1
fi
if [[ $first_load_bitmap != 0 ]]; then
    printf 'PS4_SHELL_FIRST_LOAD_BITMAP is disabled after the ShellUI module-start crash\n' >&2
    exit 1
fi
if [[ $auto_test != 0 && $auto_test != 1 ]]; then
    printf 'WINSHIPPING_SHELL_AUTO_TEST must be 0 or 1\n' >&2
    exit 1
fi
if [[ $auto_receiver != 0 && $auto_receiver != 1 ]]; then
    printf 'WINSHIPPING_SHELL_AUTO_RECEIVER must be 0 or 1\n' >&2
    exit 1
fi
if [[ $auto_receiver == 1 && $auto_test != 1 ]]; then
    printf 'WINSHIPPING_SHELL_AUTO_RECEIVER requires WINSHIPPING_SHELL_AUTO_TEST=1\n' >&2
    exit 1
fi
if [[ $menu_mode == 1 && ( $auto_test != 1 || $auto_receiver != 0 || $retained_experiment != 1 || $ps4debug_protect != 1 ) ]]; then
    printf 'Winshipping ShellUI menu requires auto install, retained texture, ps4debug protection, and no raster receiver\n' >&2
    exit 1
fi
if [[ $texture_diag == 1 && ( $auto_test != 1 || $auto_receiver != 0 || $ps4debug_protect != 1 ) ]]; then
    printf 'ShellUI texture diagnostic requires auto install, ps4debug protection, and no raster receiver\n' >&2
    exit 1
fi
if [[ $short_protect != 0 && $short_protect != 1 ]]; then
    printf 'WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT must be 0 or 1\n' >&2
    exit 1
fi
if [[ $short_protect == 1 && $auto_test != 1 ]]; then
    printf 'WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT requires WINSHIPPING_SHELL_AUTO_TEST=1\n' >&2
    exit 1
fi
if [[ $ps4debug_protect != 0 && $ps4debug_protect != 1 ]]; then
    printf 'WINSHIPPING_SHELL_PS4DEBUG_PROTECT must be 0 or 1\n' >&2
    exit 1
fi
if [[ $ps4debug_protect == 1 ]]; then
    if [[ $auto_test != 1 || $short_protect != 0 ]]; then
        printf 'WINSHIPPING_SHELL_PS4DEBUG_PROTECT requires auto test and short protection disabled\n' >&2
        exit 1
    fi
fi

for required in "$toolchain/link.x" "$toolchain/bin/linux/create-fself" "$toolchain/lib/libmonosgen.so" "$toolchain/lib/libkernel.so" "$goldhen_sdk/build/crtprx.o" "$goldhen_sdk/libGoldHEN_Hook.a"; do
    if [[ ! -f $required ]]; then
        printf 'Missing PS4 ShellUI build component: %s\n' "$required" >&2
        exit 1
    fi
done

mkdir -p -- "$output_dir"
extra_sources=()
extra_objects=()
receiver_sources=()
receiver_objects=()
receiver_exports=()
receiver_link_libraries=()
if [[ $menu_mode == 0 && $texture_diag == 0 ]]; then
    receiver_sources=("$source_dir/FrameReceiver.c")
    receiver_objects=("$output_dir/FrameReceiver.o")
    receiver_exports=(--export-dynamic-symbol=shell_probe_show_bitmap_on_ui_thread --export-dynamic-symbol=shell_probe_hide_bitmap_on_ui_thread --export-dynamic-symbol=shell_probe_show_raster_on_ui_thread --export-dynamic-symbol=shell_probe_receiver_start --export-dynamic-symbol=shell_probe_receiver_stop)
    receiver_link_libraries=(-lSceNet)
fi
if [[ $texture_diag == 1 ]]; then
    extra_sources+=("$source_dir/diag/RetainedTextureProbe.c" "$source_dir/diag/SeedPng.c")
    extra_objects+=("$output_dir/RetainedTextureProbe.o" "$output_dir/SeedPng.o")
fi
if [[ $ps4debug_protect == 1 ]]; then
    extra_sources+=("$source_dir/ShellPs4debugProtect.c")
    extra_objects+=("$output_dir/ShellPs4debugProtect.o")
fi
if [[ $menu_mode == 1 ]]; then
    extra_sources+=("$source_dir/ShellMenuBridge.c" "$source_dir/ShellPadSampler.c" "$source_dir/ShellPadQueue.c")
    if [[ $frame_pool == 1 ]]; then extra_sources+=("$source_dir/ShellFramePool.c"); fi
    for source in "${extra_sources[@]}"; do
        if [[ $source == "$source_dir/ShellPs4debugProtect.c" ]]; then continue; fi
        extra_objects+=("$output_dir/$(basename -- "${source%.c}").o")
    done
fi
for source in "$source_dir/Entry.c" "$source_dir/ShellSingleton.c" "$source_dir/ShellWidget.c" "$source_dir/PuiInventory.c" "$source_dir/PuiBitmap.c" "$source_dir/MenuTileBuffers.c" "$source_dir/MenuSeedPng.c" "$source_dir/RetainedCanvas.c" "$source_dir/ShellMenuPlacement.c" "$source_dir/ShellTarget.c" "$source_dir/ShellLog.c" "$source_dir/FrameRead.c" "$source_dir/FrameEventMailbox.c" "$source_dir/ShellUpdateHook.c" "$source_dir/ShellUpdateChain.c" "$source_dir/ShellUpdateInstall.c" "${receiver_sources[@]}" "${extra_sources[@]}"; do
    object="$output_dir/$(basename -- "${source%.c}").o"
    clang --target=x86_64-pc-freebsd12-elf -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -fPIC -ffreestanding -fno-common -D_GNU_SOURCE=1 -D__ORBIS__=1 -D__PS4__=1 -DWINSHIPPING_SHELL_MENU_MODE="$menu_mode" -DWINSHIPPING_SHELL_FRAME_POOL="$frame_pool" -DWINSHIPPING_SHELL_TEXTURE_DIAG="$texture_diag" -DWINSHIPPING_SHELL_RETAINED_TEXTURE_EXPERIMENT="$retained_experiment" -DWINSHIPPING_SHELL_AUTO_TEST="$auto_test" -DWINSHIPPING_SHELL_AUTO_RECEIVER="$auto_receiver" -DWINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT="$short_protect" -DWINSHIPPING_SHELL_PS4DEBUG_PROTECT="$ps4debug_protect" -isysroot "$toolchain" -isystem "$toolchain/include" -I"$goldhen_sdk/include" -I"$source_dir" -c "$source" -o "$object"
done

menu_link_libraries=()
menu_exports=()
if [[ $menu_mode == 1 ]]; then
    for required in "$toolchain/lib/libc++.a" "$toolchain/lib/libc++abi.a" "$toolchain/lib/libunwind.a" "$toolchain/lib/libc.a" "$toolchain/lib/libScePad.so" "$toolchain/lib/libSceUserService.so"; do
        if [[ ! -f $required ]]; then
            printf 'Missing PS4 menu build component: %s\n' "$required" >&2
            exit 1
        fi
    done
    python3 "$repo_root/src/platform/ps4/assets/build-item-icon-bundle.py" --source "$repo_root/assets/item-icons" --output "$output_dir/item-icons.bundle"
    (cd "$output_dir" && objcopy -I binary -O elf64-x86-64 -B i386:x86-64 --rename-section .data=.rodata,alloc,load,readonly,data,contents item-icons.bundle item-icons-bundle.o)
    extra_objects+=("$output_dir/item-icons-bundle.o")
    cpp_sources=("$source_dir/menu/ShellMenu.cpp" "$source_dir/menu/ShellMenuConfig.cpp" "$source_dir/runtime/ShellGameSession.cpp" "$source_dir/runtime/ShellAgentClient.cpp" "$source_dir/runtime/RemoteGame.cpp" "$source_dir/runtime/ShellVehicleFlight.cpp" "$source_dir/runtime/BoatChestProjectile.cpp" "$source_dir/runtime/CannonNoSweepTravel.cpp" "$source_dir/runtime/BoatProjectileSearch.cpp" "$source_dir/runtime/VehicleFlightPlan.cpp" "$source_dir/runtime/ChestInteractDebug.cpp" "$source_dir/runtime/VehicleInteractDebug.cpp" "$source_dir/runtime/ManualChestTeleport.cpp" "$source_dir/runtime/ManualChestGeometry.cpp" "$source_dir/runtime/CannonParkingPlan.cpp" "$source_dir/runtime/CameraSnap.cpp" "$source_dir/runtime/WallClock.cpp" "$source_dir/runtime/RemoteTarget.cpp" "$source_dir/runtime/RemoteTargetNative.cpp" "$repo_root/src/platform/ps4/agent/CommandWire.cpp" "$repo_root/src/platform/ps4/agent/GameObjects.cpp" "$repo_root/src/platform/ps4/agent/CannonScanner.cpp" "$repo_root/src/platform/ps4/agent/CannonTarget.cpp" "$repo_root/src/platform/ps4/agent/ChestEligibility.cpp" "$repo_root/src/platform/ps4/agent/PlayerAvoidance.cpp" "$repo_root/src/platform/ps4/ipc/NativeLoopback.cpp" "$repo_root/src/platform/ps4/input/PadMenuSession.cpp" "$repo_root/src/platform/ps4/input/PadInput.cpp" "$repo_root/src/platform/ps4/ConfigPath.cpp" "$repo_root/src/ui/ControlMenu.cpp" "$repo_root/src/ui/ColorPicker.cpp" "$repo_root/src/ui/UiDrawList.cpp" "$repo_root/src/ui/BitmapFont.cpp" "$repo_root/src/app/MenuSettingsDefaults.cpp" "$repo_root/src/app/MenuSettings.cpp" "$repo_root/src/input/AimKey.cpp" "$repo_root/src/items/ItemRarityFilter.cpp" "$repo_root/src/items/ItemBlacklist.cpp" "$repo_root/src/items/ItemKeywordWhitelist.cpp" "$repo_root/src/overlay/Color.cpp" "$repo_root/src/world/VehicleTypes.cpp")
    cpp_sources+=("$repo_root/src/platform/ps4/memory/Ps4debugProcessMemory.cpp" "$repo_root/src/platform/ps4/memory/NativePs4debugRead.cpp" "$repo_root/src/platform/ps4/ReadPlan.cpp" "$repo_root/src/platform/ps4/WorldProbe.cpp" "$repo_root/src/platform/ps4/PlayerProbe.cpp" "$repo_root/src/platform/ps4/CameraProbe.cpp" "$repo_root/src/platform/ps4/PlayerPreview.cpp" "$repo_root/src/platform/ps4/PickupProbe.cpp" "$repo_root/src/platform/ps4/PickupPreview.cpp" "$repo_root/src/platform/ps4/ActorProbe.cpp" "$repo_root/src/platform/ps4/ActorPreview.cpp")
    cpp_sources+=("$repo_root/src/platform/ps4/game/RuntimeCapture.cpp" "$repo_root/src/platform/ps4/game/RuntimePickupCache.cpp" "$repo_root/src/platform/ps4/game/RuntimeActorCache.cpp" "$repo_root/src/platform/ps4/game/RuntimeActorMarkers.cpp" "$repo_root/src/platform/ps4/game/RuntimeItems.cpp" "$repo_root/src/platform/ps4/game/PlayerBoxSelection.cpp" "$repo_root/src/platform/ps4/game/RuntimeFovCircle.cpp" "$repo_root/src/platform/ps4/game/ActorMarkers.cpp" "$repo_root/src/platform/ps4/game/RuntimePresenterRegistration.cpp" "$repo_root/src/platform/ps4/game/TargetGuard.cpp" "$repo_root/src/platform/ps4/game/ExecutableGuardCadence.cpp")
    cpp_sources+=("$repo_root/src/platform/ps4/assets/EmbeddedItemIcons.cpp" "$repo_root/src/overlay/Projection.cpp" "$repo_root/src/overlay/BoxFrame.cpp" "$repo_root/src/ui/ItemOverlay.cpp" "$repo_root/src/ui/ItemIconCatalog.cpp" "$repo_root/src/ui/WorldObjectOverlay.cpp" "$repo_root/src/items/AmmoPickup.cpp" "$repo_root/src/items/ItemTracerProjection.cpp" "$repo_root/src/chests/ChestClassIdentity.cpp" "$repo_root/src/chests/ChestCard.cpp" "$repo_root/src/aim/AimFov.cpp" "$repo_root/src/math/Finite.cpp")
    for source in "${cpp_sources[@]}"; do
        object="$output_dir/$(basename -- "${source%.cpp}").o"
        exception_mode=-fno-exceptions
        if [[ $source == "$repo_root/src/app/MenuSettings.cpp" ]]; then exception_mode=-fexceptions; fi
        clang++ --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -fPIC -ffreestanding "$exception_mode" -fno-rtti -D_GNU_SOURCE=1 -DWINSHIPPING_PS4=1 -D__ORBIS__=1 -DWINSHIPPING_WIRE_VERSION="$wire_version" -nostdinc++ -isysroot "$toolchain" -isystem "$toolchain/include" -isystem "$toolchain/include/c++/v1" -I"$goldhen_sdk/include" -I"$repo_root/src" -I"$source_dir/menu" -c "$source" -o "$object"
        extra_objects+=("$object")
    done
    bash "$repo_root/tests/check_ps4_float_abs_calls.sh" "$output_dir"
    menu_link_libraries=(-lc++ -lc++abi -lunwind -lc -lScePad -lSceUserService -lSceNet -lm)
    menu_exports=(--export-dynamic-symbol=g_shellMenuBridgeStats --export-dynamic-symbol=g_shellGameReadStats --export-dynamic-symbol=g_shellAgentStats --export-dynamic-symbol=g_shellVehicleFlightStats --export-dynamic-symbol=g_shellCannonNoSweepStats --export-dynamic-symbol=shell_menu_identity --export-dynamic-symbol=shell_update_callback)
fi
diag_exports=()
if [[ $texture_diag == 1 ]]; then diag_exports=(--export-dynamic-symbol=g_shellTextureDiagStats --export-dynamic-symbol=shell_texture_diag_identity); fi
identity_exports=()
if [[ $texture_diag == 0 ]]; then identity_exports=(--export-dynamic-symbol=shell_probe_identity); fi
ld.lld "$goldhen_sdk/build/crtprx.o" "$output_dir/Entry.o" "$output_dir/ShellSingleton.o" "$output_dir/ShellWidget.o" "$output_dir/PuiInventory.o" "$output_dir/PuiBitmap.o" "$output_dir/MenuTileBuffers.o" "$output_dir/MenuSeedPng.o" "$output_dir/RetainedCanvas.o" "$output_dir/ShellMenuPlacement.o" "$output_dir/ShellTarget.o" "$output_dir/ShellLog.o" "$output_dir/FrameRead.o" "$output_dir/FrameEventMailbox.o" "${receiver_objects[@]}" "$output_dir/ShellUpdateHook.o" "$output_dir/ShellUpdateChain.o" "$output_dir/ShellUpdateInstall.o" "${extra_objects[@]}" -o "$output_dir/$artifact_basename.elf" -m elf_x86_64 -pie -e _init --script "$toolchain/link.x" --export-dynamic-symbol=plugin_load --export-dynamic-symbol=plugin_unload --export-dynamic-symbol=g_pluginName --export-dynamic-symbol=g_pluginDesc --export-dynamic-symbol=g_pluginAuth --export-dynamic-symbol=g_pluginVersion "${identity_exports[@]}" --export-dynamic-symbol=shell_probe_inspect_context --export-dynamic-symbol=shell_probe_inspect_update_entry --export-dynamic-symbol=shell_probe_install_update_chain --export-dynamic-symbol=shell_probe_remove_update_chain --export-dynamic-symbol=shell_probe_request_bitmap_hide --export-dynamic-symbol=g_shellUpdateHookStats --export-dynamic-symbol=g_shellUpdateWorkerResult --export-dynamic-symbol=g_shellUpdateProtectionTrace --export-dynamic-symbol=g_shellUpdateShortProtectionTrace --export-dynamic-symbol=g_shellUpdateMaxProtectionTrace "${receiver_exports[@]}" "${menu_exports[@]}" "${diag_exports[@]}" --eh-frame-hdr -z max-page-size=0x4000 -z common-page-size=0x4000 -L"$toolchain/lib" -L"$goldhen_sdk" -lGoldHEN_Hook -lkernel -lSceLibcInternal -lmonosgen "${receiver_link_libraries[@]}" "${menu_link_libraries[@]}"
if [[ $menu_mode == 1 ]] && readelf -Ws "$output_dir/$artifact_basename.elf" | grep -E 'shell_(probe_)?receiver_' >/dev/null; then
    printf 'ShellUI menu unexpectedly contains the legacy frame receiver\n' >&2
    exit 1
fi
if [[ $menu_mode == 1 ]] && readelf --dyn-syms -W "$output_dir/$artifact_basename.elf" | grep -E 'shell_probe_(show_bitmap|hide_bitmap|show_raster)_on_ui_thread' >/dev/null; then
    printf 'ShellUI menu unexpectedly exports a legacy manual display entry\n' >&2
    exit 1
fi
mapfile -t shim_ops < <(objdump -d --disassemble=shell_update_callback "$output_dir/$artifact_basename.elf" | awk '/<shell_update_callback>:/ { active = 1; next } active && /^[[:space:]]*[[:xdigit:]]+:/ { sub(/^.*\t/, ""); print; next } active && /^$/ { exit }')
if [[ ${#shim_ops[@]} -ne 7 || ${shim_ops[0]} != endbr64 || ${shim_ops[1]} != 'push   %rcx' || ${shim_ops[2]} != *g_shellUpdateHookStats* || ${shim_ops[3]} != 'mov    0x10(%rax),%rax' || ${shim_ops[4]} != 'call   *%rax' || ${shim_ops[5]} != 'pop    %rcx' || ${shim_ops[6]} != *'<shell_update_after_original>'* ]]; then
    printf 'ShellUI update shim no longer calls the saved GoldHEN target before C work\n' >&2
    exit 1
fi
if readelf -rW "$output_dir/$artifact_basename.elf" | grep -Eq 'R_X86_64_(TLS|DTP|TPOFF|GOTTPOFF)'; then
    printf 'ShellUI probe contains unsupported TLS relocations\n' >&2
    exit 1
fi
for symbol in plugin_load plugin_unload g_pluginName g_shellUpdateWorkerResult; do
    if ! readelf --dyn-syms -W "$output_dir/$artifact_basename.elf" | awk -v expected="$symbol" '$5 == "GLOBAL" && $6 == "DEFAULT" && $7 != "UND" && $8 == expected { found = 1 } END { exit !found }'; then
        printf 'ShellUI probe does not export required GoldHEN dynamic symbol: %s\n' "$symbol" >&2
        exit 1
    fi
done
if strings "$output_dir/$artifact_basename.elf" | grep -Fq 'GetDelegateForFunctionPointer'; then
    printf 'ShellUI probe still contains the retired Mono delegate conversion path\n' >&2
    exit 1
fi
if readelf -Ws "$output_dir/$artifact_basename.elf" | grep -Eq 'UND .* (Detour_|sceVideoOut)'; then
    printf 'ShellUI probe imports a prohibited detour or VideoOut function\n' >&2
    exit 1
fi
OO_PS4_TOOLCHAIN="$toolchain" "$toolchain/bin/linux/create-fself" -in="$output_dir/$artifact_basename.elf" -out="$output_dir/$artifact_basename.oelf" -lib="$output_dir/$artifact_basename.prx" --paid 0x3800000000000011
printf 'PS4 ShellUI artifact: %s\n' "$output_dir/$artifact_basename.prx"
