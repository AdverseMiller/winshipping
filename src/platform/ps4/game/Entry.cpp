#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/PlayerPreview.hpp"
#include "platform/ps4/PickupPreview.hpp"
#include "platform/ps4/assets/EmbeddedItemIcons.hpp"
#include "platform/ps4/game/SceneComposer.hpp"
#ifdef WINSHIPPING_PS4_EARLY_PIXEL
#include "platform/ps4/game/EarlyColorProbe.hpp"
#include "platform/ps4/game/EarlyMenuFrame.hpp"
#endif
#include "platform/ps4/game/NativeOneShotActivation.hpp"
#include "platform/ps4/game/NativeRuntime.hpp"
#include "platform/ps4/game/RuntimePresenterRegistration.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/game/DebugLog.hpp"
#include "platform/ps4/input/NativePadRead.hpp"
#include "platform/ps4/input/PadMenuSession.hpp"
#include "platform/ps4/memory/NativeKernelRead.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"
#include "platform/ps4/transport/Frame.hpp"
#include "platform/ps4/transport/RasterWire.h"
#include "platform/ps4/display/ingame/ShaderBundle.hpp"
#include "ui/ItemOverlay.hpp"

#include <orbis/libkernel.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#ifdef WINSHIPPING_PS4_EARLY_PIXEL
extern "C" int winshipping_early_pixel_stop_for_unload();
#elif !defined(WINSHIPPING_PS4_INERT)
extern "C" int winshipping_production_stop_for_unload();
#endif

namespace {

using Winshipping::Ps4::Game::debugLogf;

int running;
constexpr int Idle = 0;
constexpr int Diagnostic = 1;
constexpr int Runtime = 2;
constexpr int Stopping = 3;
constexpr int Unloading = 4;
std::uint64_t frameSequence;
std::uint64_t rasterSequence;

bool beginDiagnostic() {
    int expected = Idle;
    return __atomic_compare_exchange_n(&running, &expected, Diagnostic, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

int stopForUnload() {
#ifdef WINSHIPPING_PS4_EARLY_PIXEL
    if (winshipping_early_pixel_stop_for_unload() != 0) return -6;
#elif !defined(WINSHIPPING_PS4_INERT)
    if (winshipping_production_stop_for_unload() != 0) return -6;
#endif
    int current = __atomic_load_n(&running, __ATOMIC_ACQUIRE);
    for (;;) {
        if (current == Unloading) return 0;
        if (current == Diagnostic || current == Stopping) return -6;
        int expected = current;
        if (__atomic_compare_exchange_n(&running, &expected, current == Idle ? Unloading : Stopping, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) break;
        current = expected;
    }
    if (current == Idle) {
        if (!Winshipping::Ps4::Game::nativeIngamePresenterCanUnload()) { __atomic_store_n(&running, Idle, __ATOMIC_RELEASE); return -21; }
        return 0;
    }
    const int result = Winshipping::Ps4::Game::stopNativeRuntime();
    if (result == 0 && !Winshipping::Ps4::Game::nativeIngamePresenterCanUnload()) { __atomic_store_n(&running, Idle, __ATOMIC_RELEASE); return -21; }
    __atomic_store_n(&running, result == 0 ? Unloading : Runtime, __ATOMIC_RELEASE);
    return result;
}

int snapshotOnce() {
    Winshipping::Ps4::NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, Winshipping::Ps4::readCurrentProcessSafely};
    std::string error;
    const auto target = Winshipping::Ps4::Game::guardedTarget(memory, error);
    if (!target) { debugLogf("winshipping PS4 snapshot: target guard failed: %s\n", error.c_str()); return -2; }
    const auto players = Winshipping::Ps4::probePlayers(memory, target->world, error);
    if (!players) { debugLogf("winshipping PS4 snapshot: player probe failed: %s\n", error.c_str()); return -3; }
    const auto camera = Winshipping::Ps4::probeCamera(memory, target->world, error);
    if (!camera) { debugLogf("winshipping PS4 snapshot: camera probe failed: %s\n", error.c_str()); return -4; }
    constexpr OverlayViewport viewport{1920, 1080};
    const auto preview = Winshipping::Ps4::projectPlayerPreview(memory, *players, *camera, viewport);
    if (!Winshipping::Ps4::Game::targetStillCurrent(memory, *target, error)) { debugLogf("winshipping PS4 snapshot: target changed during read: %s\n", error.c_str()); return -5; }
    std::array<Winshipping::Ps4::Transport::BoxCoordinates, Winshipping::Ps4::Transport::MaximumBoxes> coordinates{};
    if (preview.boxes.size() > coordinates.size()) return -7;
    for (std::size_t index = 0; index < preview.boxes.size(); ++index) coordinates[index] = Winshipping::Ps4::Transport::BoxCoordinates{preview.boxes[index].box.x, preview.boxes[index].box.y, preview.boxes[index].box.width, preview.boxes[index].box.height};
    Winshipping::Ps4::Transport::Frame frame{};
    if (!Winshipping::Ps4::Transport::makeFrame(frame, frameSequence + 1, static_cast<std::uint16_t>(viewport.width), static_cast<std::uint16_t>(viewport.height), coordinates.data(), preview.boxes.size())) { sceKernelDebugOutText(0, "winshipping PS4 snapshot: frame validation failed\n"); return -7; }
    frameSequence = frame.header.sequence;
    debugLogf("winshipping PS4 snapshot: pid=%d frame_seq=%llu states=%zu states_end=%zu pawns=%zu boxes=%zu stale=%zu attached=%zu bad_capsule=%zu bad_projection=%zu offscreen=%zu fov=%.1f viewport=1920x1080 visibility=unknown no_draw=1\n", target->pid, static_cast<unsigned long long>(frame.header.sequence), players->rawCount, players->finalCount, players->resolvedPawns, preview.boxes.size(), preview.staleSkipped, preview.attachedSkipped, preview.capsuleRejected, preview.projectionRejected, preview.offscreenSkipped, camera->view.fov);
    const std::size_t limit = preview.boxes.size() < 16 ? preview.boxes.size() : 16;
    for (std::size_t index = 0; index < limit; ++index) {
        const auto& candidate = preview.boxes[index];
        debugLogf("winshipping PS4 snapshot: box[%zu] team=%u downed=%d x=%u y=%u w=%u h=%u capsule_h=%.1f capsule_r=%.1f\n", index, static_cast<unsigned>(candidate.team), candidate.box.downed ? 1 : 0, candidate.box.x, candidate.box.y, candidate.box.width, candidate.box.height, candidate.capsuleHalfHeight, candidate.capsuleRadius);
    }
    return 0;
}

int padOnce() {
    Winshipping::Ps4::NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, Winshipping::Ps4::readCurrentProcessSafely};
    std::string error;
    const auto target = Winshipping::Ps4::Game::guardedTarget(memory, error);
    if (!target) { debugLogf("winshipping PS4 pad: target guard failed: %s\n", error.c_str()); return -2; }
    const auto sample = Winshipping::Ps4::Input::readNativePadOnce();
    if (!Winshipping::Ps4::Game::targetStillCurrent(memory, *target, error)) { debugLogf("winshipping PS4 pad: target changed during read: %s\n", error.c_str()); return -5; }
    if (!sample) { debugLogf("winshipping PS4 pad: read failed code=%d user=%d handle=%d\n", static_cast<int>(sample.error), sample.user, sample.handle); return -8; }
    debugLogf("winshipping PS4 pad: pid=%d user=%d handle=%d buttons=0x%08x timestamp=%llu menu=%d up=%d right=%d down=%d left=%d confirm=%d cancel=%d read_only=1 no_draw=1\n", target->pid, sample.user, sample.handle, sample.state.buttons, static_cast<unsigned long long>(sample.state.timestamp), sample.translated.isDown(Winshipping::Platform::Key::Menu), sample.translated.isDown(Winshipping::Platform::Key::Up), sample.translated.isDown(Winshipping::Platform::Key::Right), sample.translated.isDown(Winshipping::Platform::Key::Down), sample.translated.isDown(Winshipping::Platform::Key::Left), sample.translated.isDown(Winshipping::Platform::Key::Confirm), sample.translated.isDown(Winshipping::Platform::Key::Cancel));
    return 0;
}

int sceneOnce(bool stage) {
    Winshipping::Ps4::NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, Winshipping::Ps4::readCurrentProcessSafely};
    std::string error;
    const auto target = Winshipping::Ps4::Game::guardedTarget(memory, error);
    if (!target) { debugLogf("winshipping PS4 scene: target guard failed: %s\n", error.c_str()); return -2; }
    const auto players = Winshipping::Ps4::probePlayers(memory, target->world, error);
    if (!players) { debugLogf("winshipping PS4 scene: player probe failed: %s\n", error.c_str()); return -3; }
    const auto camera = Winshipping::Ps4::probeCamera(memory, target->world, error);
    if (!camera) { debugLogf("winshipping PS4 scene: camera probe failed: %s\n", error.c_str()); return -4; }
    const auto pickups = Winshipping::Ps4::probePickups(memory, target->imageBase, target->world, error, 128);
    if (!pickups) { debugLogf("winshipping PS4 scene: pickup probe failed: %s\n", error.c_str()); return -10; }
    constexpr OverlayViewport viewport{1920, 1080};
    const auto playerPreview = Winshipping::Ps4::projectPlayerPreview(memory, *players, *camera, viewport);
    const auto pickupPreview = Winshipping::Ps4::projectPickupPreview(memory, *pickups, *camera, viewport);
    auto icons = Winshipping::Ps4::Assets::embeddedItemIconCatalog();
    Vancar::Ui::UiDrawList itemUi;
    Winshipping::Ui::drawItemMarkers(itemUi, icons, pickupPreview.markers, viewport.width, viewport.height);
    MenuSettings effective;
    MenuSettings persistent = effective;
    Winshipping::Ps4::Input::PadMenuSession menu;
    menu.setGameAttached(true);
    menu.update(Winshipping::Ps4::Input::PadButton::Options | Winshipping::Ps4::Input::PadButton::TouchPad, viewport, std::chrono::steady_clock::now(), effective, persistent, {});
    if (!menu.visible() || menu.frame().empty()) { sceKernelDebugOutText(0, "winshipping PS4 scene: shared menu draw list is unavailable\n"); return -11; }
    std::vector<Unreal::PlayerBox> boxes;
    boxes.reserve(playerPreview.boxes.size());
    for (const auto& candidate : playerPreview.boxes) boxes.push_back(candidate.box);
    const Winshipping::Overlay::BoxPalette palette{{238, 196, 84}, {238, 196, 84}, {255, 165, 0}};
    std::vector<std::uint8_t> frame;
    if (!Winshipping::Ps4::Game::composeSceneFrame(frame, rasterSequence + 1, viewport, boxes, palette, &itemUi, &menu.frame())) { sceKernelDebugOutText(0, "winshipping PS4 scene: raster frame composition failed\n"); return -12; }
    WinshippingPs4RasterHeader header{};
    if (winshipping_ps4_validate_raster_frame(frame.data(), frame.size(), 0, &header) != WINSHIPPING_PS4_RASTER_NONE || !Winshipping::Ps4::Game::targetStillCurrent(memory, *target, error)) { debugLogf("winshipping PS4 scene: frame or target validation failed: %s\n", error.c_str()); return -13; }
    if (stage && !Winshipping::Ps4::Game::stageNativeIngameDiagnosticFrame(frame.data(), frame.size(), viewport)) { sceKernelDebugOutText(0, "winshipping PS4 scene: in-game diagnostic frame staging failed\n"); return -18; }
    rasterSequence = header.sequence;
    debugLogf("winshipping PS4 scene: pid=%d seq=%llu states=%zu boxes=%zu pickups=%zu item_commands=%zu menu_commands=%zu frame_bytes=%zu rect=(%u,%u,%u,%u) pickup_truncated=%d staged=%d no_draw=1\n", target->pid, static_cast<unsigned long long>(header.sequence), players->rawCount, boxes.size(), pickupPreview.markers.size(), itemUi.commands().size(), menu.frame().commands().size(), frame.size(), header.contentX, header.contentY, header.contentWidth, header.contentHeight, pickups->truncated ? 1 : 0, stage ? 1 : 0);
    return 0;
}

int activateStagedFrame(Winshipping::Ps4::Ingame::GpuMode gpuMode, bool observedNeoDiagnostic) {
    const auto ownership = Winshipping::Ps4::Game::retainNativeIngamePresenterForProcessLifetime();
    const auto* shader = winshipping_ps4_shader_bundle();
    if (!ownership || !shader) return -18;
    Winshipping::Ps4::Game::NativeOneShotActivationRequest request{ownership, gpuMode, *shader, 0};
#ifdef WINSHIPPING_PS4_EARLY_NEO_OBSERVED
    if (observedNeoDiagnostic) {
        request.descriptorPolicy = Winshipping::Ps4::Ingame::GnmDescriptorPolicy::ObservedNeoTarget;
#ifdef WINSHIPPING_PS4_EARLY_NEO_BURST
#ifdef WINSHIPPING_PS4_EARLY_NEO_MENU
        request.burstFrameCount = Winshipping::Ps4::Game::EarlyMenuBurstFrames;
#else
        request.burstFrameCount = 90u;
#endif
        request.burstDelaySeconds = 45u;
#endif
    }
#else
    (void)observedNeoDiagnostic;
#endif
    const auto report = Winshipping::Ps4::Game::activateNativeIngameOneShotNative(request);
    debugLogf("winshipping PS4 one-shot: error=%u resource=%u import=%u slots=%u owner_pinned=%d gnm_prepared=%d\n", static_cast<unsigned>(report.error), static_cast<unsigned>(report.resourceError), static_cast<unsigned>(report.imports.error), report.imports.attemptedSlots, report.ownerPinned ? 1 : 0, report.gnmPrepared ? 1 : 0);
    return report ? 0 : -23;
}

}

extern "C" {

#ifdef WINSHIPPING_PS4_SHELL_PRODUCER
__attribute__((visibility("default"))) const char* g_pluginName = "winshipping_shell_producer";
__attribute__((visibility("default"))) const char* g_pluginDesc = "Winshipping game raster producer for ShellUI";
#else
__attribute__((visibility("default"))) const char* g_pluginName = "winshipping_native_snapshot_probe";
__attribute__((visibility("default"))) const char* g_pluginDesc = "Inert PS4 snapshot and integrated frame preparer";
#endif
__attribute__((visibility("default"))) const char* g_pluginAuth = "Winshipping";
__attribute__((visibility("default"))) std::uint32_t g_pluginVersion = 0x00000100;

__attribute__((visibility("default"))) int winshipping_snapshot_probe_run() {
    if (!beginDiagnostic()) return -6;
    const int result = snapshotOnce();
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_pad_probe_run() {
    if (!beginDiagnostic()) return -6;
    const int result = padOnce();
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_scene_probe_run() {
    if (!beginDiagnostic()) return -6;
    const int result = sceneOnce(false);
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_scene_stage_once() {
    if (!beginDiagnostic()) return -6;
    const int result = sceneOnce(true);
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_scene_activate_once() {
    if (!beginDiagnostic()) return -6;
    constexpr OverlayViewport viewport{1920, 1080};
    const std::int32_t neoMode = sceKernelIsNeoMode();
    const auto gpuMode = neoMode == 0 ? Winshipping::Ps4::Ingame::GpuMode::Base : neoMode == 1 ? Winshipping::Ps4::Ingame::GpuMode::Neo : Winshipping::Ps4::Ingame::GpuMode::Unknown;
    int result = -18;
    if (gpuMode == Winshipping::Ps4::Ingame::GpuMode::Unknown) debugLogf("winshipping PS4 one-shot: unsupported active GPU mode=%d\n", neoMode);
    else if (!Winshipping::Ps4::Game::configureNativeIngameFrameSink(viewport)) sceKernelDebugOutText(0, "winshipping PS4 one-shot: in-game sink configuration failed\n");
    else if (!Winshipping::Ps4::Game::configureNativeIngamePresenter(1, 1)) sceKernelDebugOutText(0, "winshipping PS4 one-shot: presenter configuration failed\n");
    else {
        result = sceneOnce(true);
        if (result == 0) result = activateStagedFrame(gpuMode, false);
    }
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

#ifdef WINSHIPPING_PS4_EARLY_PIXEL
__attribute__((visibility("default"))) int winshipping_early_pixel_activate_once() {
    if (!beginDiagnostic()) return -6;
    int result = -18;
    try {
        Winshipping::Ps4::NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, Winshipping::Ps4::readCurrentProcessSafely};
        std::string error;
        const auto initial = Winshipping::Ps4::Game::guardedExecutable(memory, error);
        if (!initial) debugLogf("winshipping PS4 early pixel: executable guard failed: %s\n", error.c_str());
        else {
            const std::int32_t neoMode = sceKernelIsNeoMode();
            const auto gpuMode = neoMode == 0 ? Winshipping::Ps4::Ingame::GpuMode::Base : neoMode == 1 ? Winshipping::Ps4::Ingame::GpuMode::Neo : Winshipping::Ps4::Ingame::GpuMode::Unknown;
            constexpr OverlayViewport viewport = Winshipping::Ps4::Game::EarlyMenuViewport;
            std::vector<std::uint8_t> frame;
            if (gpuMode == Winshipping::Ps4::Ingame::GpuMode::Unknown) debugLogf("winshipping PS4 early pixel: unsupported active GPU mode=%d\n", neoMode);
            else if (!Winshipping::Ps4::Game::configureNativeIngameFrameSink(viewport)) sceKernelDebugOutText(0, "winshipping PS4 early pixel: in-game sink configuration failed\n");
            else if (!Winshipping::Ps4::Game::configureNativeIngamePresenter(1, 1)) sceKernelDebugOutText(0, "winshipping PS4 early pixel: presenter configuration failed\n");
#ifdef WINSHIPPING_PS4_EARLY_NEO_MENU
            else if (!Winshipping::Ps4::Game::buildEarlyMenuFrame(frame, 1, viewport)) sceKernelDebugOutText(0, "winshipping PS4 early pixel: menu frame preparation failed\n");
#elif defined(WINSHIPPING_PS4_EARLY_NEO_OBSERVED)
            else if (!Winshipping::Ps4::Game::buildEarlyColorProbe(frame, 1, viewport)) sceKernelDebugOutText(0, "winshipping PS4 early pixel: color probe preparation failed\n");
#else
            else if (!Winshipping::Ps4::Game::buildEarlyMenuFrame(frame, 1, viewport)) sceKernelDebugOutText(0, "winshipping PS4 early pixel: menu frame preparation failed\n");
#endif
            else if (!Winshipping::Ps4::Game::stageNativeIngameDiagnosticFrame(frame.data(), frame.size(), viewport)) sceKernelDebugOutText(0, "winshipping PS4 early pixel: frame staging failed\n");
            else {
                const auto current = Winshipping::Ps4::Game::guardedExecutable(memory, error);
                if (!current || current->pid != initial->pid || current->imageBase != initial->imageBase) debugLogf("winshipping PS4 early pixel: executable changed before activation: %s\n", error.c_str());
                else result = activateStagedFrame(gpuMode, true);
            }
        }
    } catch (...) {
        result = -24;
    }
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    debugLogf("winshipping PS4 early pixel: activation result=%d\n", result);
    return result;
}
#endif

__attribute__((visibility("default"))) int winshipping_runtime_start() {
    int expected = Idle;
    if (!__atomic_compare_exchange_n(&running, &expected, Runtime, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return -6;
    const int result = Winshipping::Ps4::Game::startNativeRuntime();
    if (result != 0 && !Winshipping::Ps4::Game::nativeRuntimeActive()) __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

int winshipping_runtime_start_production() {
    int expected = Idle;
    if (!__atomic_compare_exchange_n(&running, &expected, Runtime, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return -6;
    const int result = Winshipping::Ps4::Game::startNativeRuntime(Winshipping::Ps4::Game::NativeRuntimeStartMode::Production);
    if (result != 0 && !Winshipping::Ps4::Game::nativeRuntimeActive()) __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

int winshipping_runtime_start_shell() {
    int expected = Idle;
    if (!__atomic_compare_exchange_n(&running, &expected, Runtime, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return -6;
    const int result = Winshipping::Ps4::Game::startNativeRuntime(Winshipping::Ps4::Game::NativeRuntimeStartMode::ShellUi);
    if (result != 0 && !Winshipping::Ps4::Game::nativeRuntimeActive()) __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_runtime_configure_loopback(std::uint32_t width, std::uint32_t height) {
    if (!beginDiagnostic()) return -6;
    const OverlayViewport viewport{width, height};
    const int result = !Winshipping::Ps4::Game::validRuntimeViewport(viewport) ? -7 : Winshipping::Ps4::Game::configureNativeLoopbackFrameSink(viewport) ? 0 : -18;
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_runtime_configure_ingame(std::uint32_t width, std::uint32_t height) {
    if (!beginDiagnostic()) return -6;
    const OverlayViewport viewport{width, height};
    const int result = !Winshipping::Ps4::Game::validRuntimeViewport(viewport) ? -7 : Winshipping::Ps4::Game::configureNativeIngameFrameSink(viewport) ? 0 : -18;
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_runtime_configure_integrated(std::uint32_t slotCount, std::uint32_t generation) {
    if (!beginDiagnostic()) return -6;
    const int result = Winshipping::Ps4::Game::configureNativeIngamePresenter(slotCount, generation) ? 0 : -18;
    __atomic_store_n(&running, Idle, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int winshipping_runtime_prepare_integrated(const Winshipping::Ps4::Ingame::GnmPresentRequest* request, Winshipping::Ps4::Ingame::GnmFramePresentResult* output) {
    if (!request || !output) return -7;
    if (__atomic_load_n(&running, __ATOMIC_ACQUIRE) != Runtime) return -6;
    *output = Winshipping::Ps4::Game::prepareNativeIntegratedFrame(*request);
    return *output ? 0 : -22;
}

__attribute__((visibility("default"))) int winshipping_runtime_mark_integrated_submit(const Winshipping::Ps4::Ingame::GnmPreparedPresent* prepared) {
    if (!prepared) return -7;
    if (__atomic_load_n(&running, __ATOMIC_ACQUIRE) != Runtime) return -6;
    return Winshipping::Ps4::Game::markNativeIntegratedSubmissionAttempted(*prepared) ? 0 : -22;
}

__attribute__((visibility("default"))) int winshipping_runtime_cancel_integrated(const Winshipping::Ps4::Ingame::GnmPreparedPresent* prepared) {
    if (!prepared) return -7;
    if (__atomic_load_n(&running, __ATOMIC_ACQUIRE) == Unloading) return -6;
    return Winshipping::Ps4::Game::cancelNativeIntegratedFrame(*prepared) ? 0 : -22;
}

__attribute__((visibility("default"))) int winshipping_runtime_retire_integrated(const Winshipping::Ps4::Ingame::GnmPreparedPresent* prepared, std::uint64_t coherentCompletionLabel) {
    if (!prepared) return -7;
    if (__atomic_load_n(&running, __ATOMIC_ACQUIRE) == Unloading) return -6;
    return Winshipping::Ps4::Game::retireNativeIntegratedFrame(*prepared, coherentCompletionLabel) ? 0 : -22;
}

__attribute__((visibility("default"))) int winshipping_runtime_ingame_metrics(Winshipping::Ps4::Ingame::GnmPresenterMetrics* output) {
    if (!output) return -7;
    if (__atomic_load_n(&running, __ATOMIC_ACQUIRE) == Unloading) return -6;
    *output = Winshipping::Ps4::Game::nativeIngamePresenterMetrics();
    return 0;
}

__attribute__((visibility("default"))) int winshipping_runtime_stop() {
    int expected = Runtime;
    if (!__atomic_compare_exchange_n(&running, &expected, Stopping, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return expected == Idle ? 0 : -6;
    const int result = Winshipping::Ps4::Game::stopNativeRuntime();
    __atomic_store_n(&running, result == 0 ? Idle : Runtime, __ATOMIC_RELEASE);
    return result;
}

__attribute__((visibility("default"))) int plugin_unload(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    return stopForUnload();
}

int module_start(std::size_t argc, const void* argv) {
    (void)argc;
    (void)argv;
    return 0;
}

int module_stop(std::size_t argc, const void* argv) {
    (void)argc;
    (void)argv;
    return stopForUnload();
}

}
