#include "platform/ps4/game/NativeRuntime.hpp"

#include "items/ItemBlacklist.hpp"
#include "platform/ps4/assets/EmbeddedItemIcons.hpp"
#include "platform/ps4/display/ingame/ProcessLifetimeImportPin.hpp"
#include "platform/ps4/game/RuntimeCapture.hpp"
#include "platform/ps4/game/RuntimeFovCircle.hpp"
#include "platform/ps4/game/FrameMailboxSink.hpp"
#include "platform/ps4/game/LatestFrameMailbox.hpp"
#include "platform/ps4/game/LoopbackFrameSink.hpp"
#include "platform/ps4/game/RuntimePresenterRegistration.hpp"
#include "platform/ps4/game/RuntimeSession.hpp"
#include "platform/ps4/game/RuntimeThreadOwnership.hpp"
#include "platform/ps4/game/RuntimeDisplayGate.hpp"
#include "platform/ps4/game/RuntimeFrameSchedule.hpp"
#include "platform/ps4/game/RuntimeWorkerTelemetry.hpp"
#include "platform/ps4/game/ExecutableGuardCadence.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/game/DebugLog.hpp"
#include "platform/ps4/input/NativePadRead.hpp"
#include "platform/ps4/input/PadSampleContinuity.hpp"
#include "platform/ps4/memory/NativeKernelRead.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"
#include "ui/ItemOverlay.hpp"

#include <orbis/libkernel.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <utility>
#include <vector>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Game::RuntimeWorkerTelemetry winshipping_ps4_runtime_worker_telemetry{};

namespace Winshipping::Ps4::Game {
namespace {

constexpr auto ReconnectDelay = std::chrono::seconds(1);
constexpr auto MaximumBlacklistSceneAge = std::chrono::milliseconds(150);
std::mutex lifecycle;
std::atomic<bool> stopRequested{false};
std::atomic<bool> senderStopRequested{false};
std::atomic<bool> initialMenuVisible{false};
OrbisPthread worker{};
OrbisPthread senderWorker{};
enum class RuntimeState { Idle, Running };
RuntimeState state{RuntimeState::Idle};
RuntimePresenterRegistration presenter;
LatestFrameMailbox loopbackMailbox;
std::shared_ptr<Ingame::FrameMailbox> ingameMailbox;
std::shared_ptr<Ingame::GnmFramePresenter> ingamePresenterOwned;
std::atomic<Ingame::GnmFramePresenter*> ingamePresenterActive{nullptr};
NativeIngamePresenterLifetime ingamePresenterLifetime;
NativeIngameConsumerEvidence ingameConsumerEvidence;
bool ingameConfigured{};
bool loopbackConfigured{};
bool senderRunning{};
bool workerRunning{};

std::shared_ptr<Ingame::FrameMailbox> snapshotIngameMailbox() {
    std::lock_guard<std::mutex> lock(lifecycle);
    return ingameMailbox;
}

std::chrono::microseconds framePeriod(const MenuSettings& settings) {
    const auto hertz = std::clamp<std::uint16_t>(settings.overlayRefreshRateHz, 1, MaximumPs4OverlayRefreshHz);
    return std::chrono::microseconds(1000000 / hertz);
}

void runLoop() {
    const OverlayViewport viewport = presenter.viewport();
    const RuntimeFrameSink frameSink = presenter.sink();
    NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
    const ExecutableGuardCallbacks guardCallbacks{&memory, [](void* context, std::string& error) { return guardedExecutable(*static_cast<ProcessMemory*>(context), error); }, [](void*, std::string& error) { return quickExecutable(error); }};
    ExecutableGuardCadence executableGuard(guardCallbacks);
    MenuSettings settings;
    std::vector<std::string> warnings;
    std::string error;
    const auto configPath = defaultMenuSettingsPath();
    if (!loadMenuSettings(configPath, settings, warnings, error) && !error.empty()) debugLogf("winshipping PS4 runtime: config load failed: %s\n", error.c_str());
    for (const auto& warning : warnings) debugLogf("winshipping PS4 runtime: config warning: %s\n", warning.c_str());
    const bool showInitialMenu = initialMenuVisible.load(std::memory_order_acquire);
    RuntimeSession session(viewport, settings, frameSink, showInitialMenu);
    if (showInitialMenu && !session.publish({}, nullptr)) debugLogf("winshipping PS4 runtime: initial menu handoff frame could not be published\n");
    RuntimePickupCache pickupCache;
    PickupProjectionCache pickupProjectionCache;
    RuntimeActorCache actorCache;
    Input::PadSampleContinuity padContinuity;
    Ui::ItemIconCatalog icons = Assets::embeddedItemIconCatalog();
    std::vector<Unreal::ItemMarker> lastItems;
    auto lastSceneAt = std::chrono::steady_clock::time_point{};
    auto nextFrame = std::chrono::steady_clock::now();
    auto nextPad = nextFrame;
    auto nextRetry = nextFrame;
    auto lastCompletedFrameAt = std::chrono::steady_clock::time_point{};
    const auto persist = [&session, &configPath]() {
        std::string saveError;
        if (!saveMenuSettingsAtomic(configPath, session.savedSettings(), saveError)) debugLogf("winshipping PS4 runtime: config save failed: %s\n", saveError.c_str());
    };
    while (!stopRequested.load(std::memory_order_acquire)) {
        auto now = std::chrono::steady_clock::now();
        if (now >= nextPad) {
            const auto sample = Input::readNativePadOnce();
            if (session.updatePad(padContinuity.update(sample, now), now, persist) && lastSceneAt != std::chrono::steady_clock::time_point{} && now >= lastSceneAt && now - lastSceneAt <= MaximumBlacklistSceneAge) {
                const auto blacklisted = session.blacklistAtCrosshair(lastItems, persist);
                if (blacklisted) {
                    lastItems.erase(std::remove_if(lastItems.begin(), lastItems.end(), [&](const Unreal::ItemMarker& marker) { return Items::blacklisted(session.settings().itemBlacklist, marker.name); }), lastItems.end());
                    debugLogf("winshipping PS4: blacklisted loot item: %s\n", blacklisted->c_str());
                }
            }
            nextPad = now + std::chrono::milliseconds(25);
        }
        now = std::chrono::steady_clock::now();
        if (now < nextFrame || now < nextRetry) {
            const auto wake = std::min(nextPad, std::max(nextFrame, nextRetry));
            const auto wait = std::chrono::duration_cast<std::chrono::microseconds>(wake - now).count();
            sceKernelUsleep(static_cast<std::uint32_t>(std::clamp<std::int64_t>(wait, 1000, 25000)));
            continue;
        }
        error.clear();
        const auto executable = executableGuard.check(now, error);
        if (!executable) {
            pickupCache.clear();
            pickupProjectionCache.clear();
            actorCache.clear();
            lastItems.clear();
            lastSceneAt = {};
            padContinuity.clear();
            session.setGameAttached(false);
            session.updatePad(0, now, persist);
            session.disconnect();
            nextRetry = now + ReconnectDelay;
            nextFrame = nextRuntimeFrameDeadline(nextFrame, std::chrono::steady_clock::now(), framePeriod(session.settings()));
            continue;
        }
        const auto world = probeWorld(memory, executable->imageBase, error);
        if (!world) {
            pickupCache.clear();
            pickupProjectionCache.clear();
            actorCache.clear();
            lastItems.clear();
            lastSceneAt = {};
            session.setGameAttached(false);
            if (!session.publish({}, nullptr)) nextRetry = now + ReconnectDelay;
            nextFrame = nextRuntimeFrameDeadline(nextFrame, std::chrono::steady_clock::now(), framePeriod(session.settings()));
            continue;
        }
        const TargetIdentity target{executable->pid, executable->imageBase, *world};
        session.setGameAttached(true);
        RuntimeScene scene;
        const auto captureStart = std::chrono::steady_clock::now();
        const bool captured = captureRuntimeScene(memory, target, viewport, session.settings(), pickupCache, actorCache, scene, error, {}, &executableGuard, &pickupProjectionCache, &winshipping_ps4_runtime_worker_telemetry);
        const auto captureCompleted = std::chrono::steady_clock::now();
        winshipping_ps4_runtime_worker_telemetry.captureNsLast = std::chrono::duration_cast<std::chrono::nanoseconds>(captureCompleted - captureStart).count();
        if (winshipping_ps4_runtime_worker_telemetry.captureNsLast > winshipping_ps4_runtime_worker_telemetry.captureNsPeak) winshipping_ps4_runtime_worker_telemetry.captureNsPeak = winshipping_ps4_runtime_worker_telemetry.captureNsLast;
        if (!captured) {
            ++winshipping_ps4_runtime_worker_telemetry.failedSceneCaptures;
            lastItems.clear();
            lastSceneAt = {};
            session.setGameAttached(false);
            if (!session.publish({}, nullptr)) nextRetry = now + ReconnectDelay;
            nextFrame = nextRuntimeFrameDeadline(nextFrame, std::chrono::steady_clock::now(), framePeriod(session.settings()));
            continue;
        }
        if (stopRequested.load(std::memory_order_acquire)) break;
        lastItems = std::move(scene.items);
        lastSceneAt = std::chrono::steady_clock::now();
        Vancar::Ui::UiDrawList overlayUi;
        drawRuntimeFovCircle(overlayUi, session.settings(), scene.cameraFovDegrees, viewport);
        if (session.settings().itemOverlayEnabled && !lastItems.empty()) Ui::drawItemMarkers(overlayUi, icons, lastItems, viewport.width, viewport.height, session.settings().itemKeywordTracers);
        if (scene.actors) overlayUi.appendFrom(*scene.actors);
        const auto publishStart = std::chrono::steady_clock::now();
        const bool published = session.publish(scene.boxes, overlayUi.empty() ? nullptr : &overlayUi);
        const auto completed = std::chrono::steady_clock::now();
        winshipping_ps4_runtime_worker_telemetry.publishNsLast = std::chrono::duration_cast<std::chrono::nanoseconds>(completed - publishStart).count();
        if (winshipping_ps4_runtime_worker_telemetry.publishNsLast > winshipping_ps4_runtime_worker_telemetry.publishNsPeak) winshipping_ps4_runtime_worker_telemetry.publishNsPeak = winshipping_ps4_runtime_worker_telemetry.publishNsLast;
        if (!published) nextRetry = now + ReconnectDelay;
        else {
            ++winshipping_ps4_runtime_worker_telemetry.completedFrames;
            if (lastCompletedFrameAt != std::chrono::steady_clock::time_point{}) winshipping_ps4_runtime_worker_telemetry.frameIntervalNsLast = std::chrono::duration_cast<std::chrono::nanoseconds>(completed - lastCompletedFrameAt).count();
            lastCompletedFrameAt = completed;
        }
        nextFrame = nextRuntimeFrameDeadline(nextFrame, completed, framePeriod(session.settings()));
    }
    session.disconnect();
}

void* threadMain(void*) {
    try { runLoop(); }
    catch (...) { sceKernelDebugOutText(0, "winshipping PS4 runtime: worker stopped after exception\n"); }
    return nullptr;
}

void senderBackoff() {
    for (unsigned attempt = 0; attempt < 100 && !senderStopRequested.load(std::memory_order_acquire); ++attempt) sceKernelUsleep(10000);
}

void* senderThreadMain(void*) {
    try {
        LoopbackFrameSink sink(makeNativeLoopbackSocketOps());
        const RuntimeFrameSink callbacks = sink.callbacks();
        MailboxFrame frame;
        std::uint64_t activeGeneration{};
        for (;;) {
            if (activeGeneration && activeGeneration != loopbackMailbox.generation()) {
                callbacks.close(callbacks.context);
                activeGeneration = 0;
            }
            if (!loopbackMailbox.take(frame)) {
                if (senderStopRequested.load(std::memory_order_acquire)) break;
                sceKernelUsleep(1000);
                continue;
            }
            if (frame.generation != loopbackMailbox.generation()) continue;
            if (activeGeneration != frame.generation) {
                callbacks.close(callbacks.context);
                activeGeneration = frame.generation;
            }
            if (!sink.connected() && !callbacks.open(callbacks.context, frame.viewport)) { senderBackoff(); continue; }
            if (frame.generation != loopbackMailbox.generation()) { callbacks.close(callbacks.context); activeGeneration = 0; continue; }
            if (!callbacks.present(callbacks.context, frame.bytes.data(), frame.bytes.size())) { senderBackoff(); continue; }
        }
        callbacks.close(callbacks.context);
    } catch (...) { sceKernelDebugOutText(0, "winshipping PS4 runtime: loopback sender stopped after exception\n"); }
    return nullptr;
}

}

bool setNativeFrameSink(RuntimeFrameSink sink, OverlayViewport verifiedViewport) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (ingamePresenterOwned || ingamePresenterLifetime.unloadApproved()) return false;
    if (!presenter.configure(sink, verifiedViewport, state != RuntimeState::Idle)) return false;
    ingameConfigured = false;
    loopbackConfigured = false;
    return true;
}

bool configureNativeLoopbackFrameSink(OverlayViewport verifiedViewport) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (ingamePresenterOwned || ingamePresenterLifetime.unloadApproved()) return false;
    if (!presenter.configure(loopbackMailbox.callbacks(), verifiedViewport, state != RuntimeState::Idle)) return false;
    ingameConfigured = false;
    loopbackConfigured = true;
    return true;
}

bool configureNativeIngameFrameSink(OverlayViewport verifiedViewport) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (state != RuntimeState::Idle || ingamePresenterOwned || ingamePresenterLifetime.unloadApproved() || !validRuntimeViewport(verifiedViewport)) return false;
    if (!ingameMailbox) {
        try { ingameMailbox = std::make_shared<Ingame::FrameMailbox>(); }
        catch (...) { return false; }
    }
    if (!presenter.configure(makeFrameMailboxSink(*ingameMailbox), verifiedViewport, state != RuntimeState::Idle)) return false;
    ingameConfigured = true;
    loopbackConfigured = false;
    return true;
}

bool stageNativeIngameDiagnosticFrame(const std::uint8_t* bytes, std::size_t length, OverlayViewport viewport) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (state != RuntimeState::Idle || !ingameConfigured || !ingameMailbox || !ingamePresenterOwned || ingamePresenterLifetime.unloadApproved() || !bytes || !length) return false;
    const OverlayViewport configured = presenter.viewport();
    if (configured.width != viewport.width || configured.height != viewport.height || !ingameMailbox->open(viewport)) return false;
    if (ingameMailbox->publish(bytes, length)) return true;
    ingameMailbox->close();
    return false;
}

void closeNativeIngameFrame() {
    const auto mailbox = snapshotIngameMailbox();
    if (mailbox) mailbox->close();
}

bool trySnapshotNativeIngameFrame(Ingame::FrameSnapshot& output) {
    const auto mailbox = snapshotIngameMailbox();
    if (!mailbox) { output = {}; return true; }
    return mailbox->trySnapshot(output);
}

Ingame::FramePlanHandoffResult prepareNativeIngameFramePlan(const Ingame::RegisteredSurface& surface, const Ingame::FlipSubmission& submission, const Ingame::UploadedFrame& uploaded) {
    const auto mailbox = snapshotIngameMailbox();
    if (!mailbox) return {{}, Ingame::FramePlanHandoffError::Inactive, 0u, 0u};
    return Ingame::prepareLatestFramePlan(*mailbox, surface, submission, uploaded);
}

bool nativeIngameFramePlanStillCurrent(const Ingame::FramePlanHandoffResult& result) {
    const auto mailbox = snapshotIngameMailbox();
    return mailbox && Ingame::framePlanStillCurrent(*mailbox, result);
}

bool configureNativeIngamePresenter(std::uint32_t slotCount, std::uint32_t generation) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (state != RuntimeState::Idle || !ingameConfigured || !ingameMailbox || ingamePresenterOwned || ingamePresenterLifetime.unloadApproved() || !slotCount || slotCount > 8u || !generation) return false;
    try { ingamePresenterOwned = std::make_shared<Ingame::GnmFramePresenter>(*ingameMailbox, slotCount, generation); }
    catch (...) { return false; }
    ingamePresenterActive.store(ingamePresenterOwned.get(), std::memory_order_release);
    return true;
}

NativeIngamePresenterOwnership retainNativeIngamePresenterForProcessLifetime() {
    std::lock_guard<std::mutex> lock(lifecycle);
    NativeIngamePresenterOwnership retained{};
    if (state != RuntimeState::Idle || !ingameConfigured || !ingameMailbox || !ingamePresenterOwned) return retained;
    const NativeIngamePresenterOwnership current{ingameMailbox, ingamePresenterOwned};
    if (!ingamePresenterLifetime.retain(current, retained)) return {};
    return retained;
}

bool bindNativeIngameConsumerEvidence(std::shared_ptr<const NativeIngameConsumerSource> source) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (state != RuntimeState::Idle || !ingameConfigured || !ingamePresenterOwned || !ingamePresenterLifetime.pinned()) return false;
    return ingameConsumerEvidence.bind(std::move(source));
}

bool nativeIngameInitialDisplayReady() {
    std::lock_guard<std::mutex> lock(lifecycle);
    const NativeIngameConsumerSample consumer = ingameConsumerEvidence.snapshot();
    return runtimeInitialDisplayReady(presenter.ready(), ingameConfigured, consumer.status) && consumer.initialReady();
}

Ingame::GnmFramePresentResult prepareNativeIntegratedFrame(const Ingame::GnmPresentRequest& request) {
    Ingame::GnmFramePresenter* renderer = ingamePresenterActive.load(std::memory_order_acquire);
    return renderer ? renderer->prepare(request) : Ingame::GnmFramePresentResult{};
}

bool nativeIntegratedFrameStillCurrent(const Ingame::GnmPreparedPresent& prepared) {
    Ingame::GnmFramePresenter* renderer = ingamePresenterActive.load(std::memory_order_acquire);
    return renderer && renderer->stillCurrent(prepared);
}

bool markNativeIntegratedSubmissionAttempted(const Ingame::GnmPreparedPresent& prepared) {
    Ingame::GnmFramePresenter* renderer = ingamePresenterActive.load(std::memory_order_acquire);
    return renderer && renderer->markSubmissionAttempted(prepared);
}

bool cancelNativeIntegratedFrame(const Ingame::GnmPreparedPresent& prepared) {
    Ingame::GnmFramePresenter* renderer = ingamePresenterActive.load(std::memory_order_acquire);
    return renderer && renderer->cancelUnsubmitted(prepared);
}

bool retireNativeIntegratedFrame(const Ingame::GnmPreparedPresent& prepared, std::uint64_t coherentCompletionLabel) {
    Ingame::GnmFramePresenter* renderer = ingamePresenterActive.load(std::memory_order_acquire);
    return renderer && renderer->retire(prepared, coherentCompletionLabel);
}

bool nativeIngamePresenterCanUnload() {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (Ingame::processLifetimeImportCallbacksPinned()) return false;
    if (ingamePresenterLifetime.pinned()) return false;
    Ingame::GnmFramePresenter* renderer = ingamePresenterActive.load(std::memory_order_acquire);
    return ingamePresenterLifetime.approveUnload(!renderer || renderer->allRetired()) && Ingame::approveProcessLifetimeImportUnload();
}

Ingame::GnmPresenterMetrics nativeIngamePresenterMetrics() {
    Ingame::GnmFramePresenter* renderer = ingamePresenterActive.load(std::memory_order_acquire);
    return renderer ? renderer->metrics() : Ingame::GnmPresenterMetrics{};
}

int startNativeRuntime(NativeRuntimeStartMode mode) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (state != RuntimeState::Idle || workerRunning || senderRunning || ingamePresenterLifetime.unloadApproved()) return -6;
    if (mode == NativeRuntimeStartMode::ShellUi && (!loopbackConfigured || ingameConfigured)) return -18;
    const NativeIngameConsumerSample consumer = ingameConsumerEvidence.snapshot();
    const bool displayReady = mode == NativeRuntimeStartMode::Production ? runtimeInitialDisplayReady(presenter.ready(), ingameConfigured, consumer.status) : runtimeDisplayReady(presenter.ready(), ingameConfigured, consumer.status);
    if (!displayReady) { sceKernelDebugOutText(0, "winshipping PS4 runtime: verified display consumer is unavailable\n"); return -18; }
    NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
    std::string error;
    if (!guardedExecutable(memory, error)) { debugLogf("winshipping PS4 runtime: executable guard failed: %s\n", error.c_str()); return -2; }
    const bool consumerCurrent = mode == NativeRuntimeStartMode::Production ? ingameConsumerEvidence.snapshot().initialReady() : ingameConsumerEvidence.stillCurrent(consumer);
    if (ingameConfigured && !consumerCurrent) { sceKernelDebugOutText(0, "winshipping PS4 runtime: display evidence changed during startup\n"); return -18; }
    stopRequested.store(false, std::memory_order_release);
    initialMenuVisible.store(mode != NativeRuntimeStartMode::Manual, std::memory_order_release);
    if (loopbackConfigured) {
        loopbackMailbox.reset();
        senderStopRequested.store(false, std::memory_order_release);
        if (scePthreadCreate(&senderWorker, nullptr, senderThreadMain, nullptr, "winshipping-loopback") != 0) { senderStopRequested.store(true, std::memory_order_release); return -19; }
        senderRunning = true;
    }
    if (scePthreadCreate(&worker, nullptr, threadMain, nullptr, "winshipping-runtime") != 0) {
        stopRequested.store(true, std::memory_order_release);
        initialMenuVisible.store(false, std::memory_order_release);
        senderStopRequested.store(true, std::memory_order_release);
        if (!joinOwnedThread(senderRunning, [] { return scePthreadJoin(senderWorker, nullptr); })) {
            state = RuntimeState::Running;
            sceKernelDebugOutText(0, "winshipping PS4 runtime: scan worker creation and sender join failed; stop must retry cleanup\n");
            return -20;
        }
        return -16;
    }
    workerRunning = true;
    state = RuntimeState::Running;
    return 0;
}

int stopNativeRuntime() {
    std::lock_guard<std::mutex> lock(lifecycle);
    if (state == RuntimeState::Idle) return 0;
    stopRequested.store(true, std::memory_order_release);
    const bool joined = joinOwnedThread(workerRunning, [] { return scePthreadJoin(worker, nullptr); });
    senderStopRequested.store(true, std::memory_order_release);
    const bool senderJoined = joinOwnedThread(senderRunning, [] { return scePthreadJoin(senderWorker, nullptr); });
    if (!workerRunning && !senderRunning) state = RuntimeState::Idle;
    return !joined ? -17 : !senderJoined ? -20 : 0;
}

bool nativeRuntimeActive() {
    std::lock_guard<std::mutex> lock(lifecycle);
    return state != RuntimeState::Idle;
}

}
