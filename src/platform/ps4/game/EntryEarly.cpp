#include "platform/ps4/display/ingame/NativeFirstDisplayEvents.hpp"
#include "platform/ps4/display/ingame/NativeIntegratedGnmCallback.hpp"
#include "platform/ps4/display/ingame/NativePassiveImportInspection.hpp"
#include "platform/ps4/display/ingame/NativePassiveVideoOutCallback.hpp"
#include "platform/ps4/game/DebugLog.hpp"
#include "platform/ps4/game/EarlyImportReadiness.hpp"
#include "platform/ps4/game/EarlyModuleInventory.hpp"
#ifdef WINSHIPPING_PS4_EARLY_MODULE_ADDR_PROBE
#include "platform/ps4/game/EarlyModuleAddressProbe.hpp"
#endif

#include <orbis/libkernel.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

extern "C" int winshipping_early_pixel_activate_once();
extern "C" {
__attribute__((visibility("default"))) std::atomic<std::uint32_t> winshipping_ps4_early_import_diagnostic{0u};
__attribute__((visibility("default"))) std::atomic<std::uint32_t> winshipping_ps4_early_import_attempts{0u};
}

namespace {

using Winshipping::Ps4::Game::EarlyImportReadinessSample;
using Winshipping::Ps4::Game::EarlyImportReadinessStatus;
using Winshipping::Ps4::Ingame::PassiveImport;

constexpr std::uint32_t MaximumReadinessAttempts = 6000u;
constexpr std::uint32_t ReadinessPauseMicroseconds = 10000u;
std::mutex workerMutex;
std::atomic<bool> stopRequested{false};
OrbisPthread worker{};
bool workerJoinable{};
bool unloading{};

EarlyImportReadinessSample probeEarlyImports(void*) {
    winshipping_ps4_early_import_attempts.fetch_add(1u, std::memory_order_relaxed);
    struct RequiredImport {
        PassiveImport which;
        std::uint64_t callback;
    };
    const std::array<RequiredImport, 4> required{{{PassiveImport::VideoOutRegister, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_register)}, {PassiveImport::VideoOutUnregister, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_unregister)}, {PassiveImport::VideoOutClose, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_close)}, {PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&winshipping_ps4_integrated_gnm_submit)}}};
    std::int32_t expectedPid{};
    std::uint64_t expectedBase{};
    for (const auto& import : required) {
        Winshipping::Ps4::Ingame::PassiveImportSnapshot snapshot{};
        Winshipping::Ps4::Ingame::NativePassiveImportDiagnostic diagnostic{};
        if (!Winshipping::Ps4::Ingame::inspectNativePassiveImport(import.which, import.callback, snapshot, &diagnostic)) return {false, import.which, diagnostic.inspection, static_cast<std::uint8_t>(diagnostic.native)};
        if (expectedPid && (snapshot.pid != expectedPid || snapshot.imageBase != expectedBase)) return {false, import.which, Winshipping::Ps4::Ingame::PassiveImportFailure::SnapshotChanged, 0u};
        expectedPid = snapshot.pid;
        expectedBase = snapshot.imageBase;
    }
    return {true, PassiveImport::GnmSubmitAndFlip, Winshipping::Ps4::Ingame::PassiveImportFailure::None, 0u};
}

bool waitBeforeRetry(void*, std::uint32_t microseconds) {
    if (stopRequested.load(std::memory_order_acquire)) return false;
    sceKernelUsleep(microseconds);
    return !stopRequested.load(std::memory_order_acquire);
}

void logFirstEvents() {
    Winshipping::Ps4::Ingame::drainNativeFirstDisplayEvents([](const Winshipping::Ps4::Ingame::NativeFirstDisplayEvent& event) {
        if (event.kind == Winshipping::Ps4::Ingame::NativeFirstDisplayEventKind::VideoOutRegister) Winshipping::Ps4::Game::debugLogf("winshipping PS4 early pixel: first register order=%llu handle=%d index=%d count=%d result=%d tracked=%d armed=%d\n", static_cast<unsigned long long>(event.order), event.handle, event.index, event.count, event.result, event.surfaceTracked ? 1 : 0, event.callbackArmed ? 1 : 0);
        else Winshipping::Ps4::Game::debugLogf("winshipping PS4 early pixel: first gnm-submit order=%llu handle=%d index=%d count=%d result=unknown tracked=%d armed=%d\n", static_cast<unsigned long long>(event.order), event.handle, event.index, event.count, event.surfaceTracked ? 1 : 0, event.callbackArmed ? 1 : 0);
    });
}

void* eventThreadMain(void*) {
    for (unsigned attempt = 0; attempt < 1800u && !stopRequested.load(std::memory_order_acquire); ++attempt) {
        logFirstEvents();
        Winshipping::Ps4::Ingame::NativeFirstDisplayEvent registration{};
        Winshipping::Ps4::Ingame::NativeFirstDisplayEvent submit{};
        if (Winshipping::Ps4::Ingame::firstVideoOutRegisterEvent.snapshot(registration) && Winshipping::Ps4::Ingame::firstGnmSubmitEvent.snapshot(submit)) break;
        sceKernelUsleep(100000u);
    }
    logFirstEvents();
    Winshipping::Ps4::Ingame::NativeFirstDisplayEvent registration{};
    Winshipping::Ps4::Ingame::NativeFirstDisplayEvent submit{};
    Winshipping::Ps4::Game::debugLogf("winshipping PS4 early pixel: event window complete register_seen=%d gnm_seen=%d\n", Winshipping::Ps4::Ingame::firstVideoOutRegisterEvent.snapshot(registration) ? 1 : 0, Winshipping::Ps4::Ingame::firstGnmSubmitEvent.snapshot(submit) ? 1 : 0);
    return nullptr;
}

void* startupThreadMain(void*) {
    try {
        winshipping_ps4_early_import_diagnostic.store(Winshipping::Ps4::Game::encodeEarlyImportReadinessDiagnostic(EarlyImportReadinessStatus::Waiting), std::memory_order_release);
        const auto readiness = Winshipping::Ps4::Game::waitForEarlyImports({nullptr, probeEarlyImports, waitBeforeRetry}, MaximumReadinessAttempts, ReadinessPauseMicroseconds);
        winshipping_ps4_early_import_attempts.store(readiness.attempts, std::memory_order_release);
        if (readiness.status == EarlyImportReadinessStatus::TimedOut) Winshipping::Ps4::Game::captureNativeEarlyModuleInventory();
#ifdef WINSHIPPING_PS4_EARLY_MODULE_ADDR_PROBE
        if (readiness.status != EarlyImportReadinessStatus::Ready) Winshipping::Ps4::Game::captureNativeEarlyModuleAddressProbe();
#endif
        winshipping_ps4_early_import_diagnostic.store(Winshipping::Ps4::Game::encodeEarlyImportReadinessDiagnostic(readiness.status, readiness.sample), std::memory_order_release);
        Winshipping::Ps4::Game::debugLogf("winshipping PS4 early pixel: readiness status=%u import=%u failure=%u native=%u attempts=%u\n", static_cast<unsigned>(readiness.status), static_cast<unsigned>(readiness.sample.which), static_cast<unsigned>(readiness.sample.failure), static_cast<unsigned>(readiness.sample.nativeFailure), readiness.attempts);
        if (readiness.status != EarlyImportReadinessStatus::Ready) return nullptr;
        if (stopRequested.load(std::memory_order_acquire)) { winshipping_ps4_early_import_diagnostic.store(Winshipping::Ps4::Game::encodeEarlyImportReadinessDiagnostic(EarlyImportReadinessStatus::Cancelled, readiness.sample), std::memory_order_release); return nullptr; }
        winshipping_ps4_early_import_diagnostic.store(Winshipping::Ps4::Game::encodeEarlyImportReadinessDiagnostic(EarlyImportReadinessStatus::ActivationStarted, readiness.sample), std::memory_order_release);
        const int result = winshipping_early_pixel_activate_once();
        winshipping_ps4_early_import_diagnostic.store(Winshipping::Ps4::Game::encodeEarlyImportReadinessDiagnostic(result == 0 ? EarlyImportReadinessStatus::ActivationSucceeded : EarlyImportReadinessStatus::ActivationFailed, readiness.sample), std::memory_order_release);
        if (result == 0) eventThreadMain(nullptr);
    } catch (...) {
        winshipping_ps4_early_import_diagnostic.store(Winshipping::Ps4::Game::encodeEarlyImportReadinessDiagnostic(EarlyImportReadinessStatus::Rejected), std::memory_order_release);
        sceKernelDebugOutText(0, "winshipping PS4 early pixel: startup worker exception\n");
    }
    return nullptr;
}

}

extern "C" __attribute__((visibility("default"))) int plugin_load(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    try {
        std::lock_guard<std::mutex> lock(workerMutex);
        if (unloading || workerJoinable) return 0;
        stopRequested.store(false, std::memory_order_release);
        winshipping_ps4_early_import_attempts.store(0u, std::memory_order_release);
        if (scePthreadCreate(&worker, nullptr, startupThreadMain, nullptr, "winshipping-early-display") == 0) workerJoinable = true;
        else {
            winshipping_ps4_early_import_diagnostic.store(Winshipping::Ps4::Game::encodeEarlyImportReadinessDiagnostic(EarlyImportReadinessStatus::WorkerCreateFailed), std::memory_order_release);
            sceKernelDebugOutText(0, "winshipping PS4 early pixel: startup worker creation failed\n");
        }
    } catch (...) {
        sceKernelDebugOutText(0, "winshipping PS4 early pixel: startup exception\n");
    }
    // GoldHEN calls plugin_unload after a nonzero return. A partial import
    // installation must keep this PRX mapped through process exit.
    return 0;
}

extern "C" int winshipping_early_pixel_stop_for_unload() {
    std::lock_guard<std::mutex> lock(workerMutex);
    unloading = true;
    stopRequested.store(true, std::memory_order_release);
    if (!workerJoinable) return 0;
    if (scePthreadJoin(worker, nullptr) != 0) return -6;
    workerJoinable = false;
    return 0;
}
