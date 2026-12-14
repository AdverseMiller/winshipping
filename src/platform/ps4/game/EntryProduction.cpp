#include "platform/ps4/display/ingame/NativeIntegratedGnmCallback.hpp"
#include "platform/ps4/display/ingame/NativePassiveImportInspection.hpp"
#include "platform/ps4/display/ingame/NativePassiveVideoOutCallback.hpp"
#include "platform/ps4/display/ingame/ShaderBundle.hpp"
#include "platform/ps4/game/DebugLog.hpp"
#include "platform/ps4/game/EarlyMenuFrame.hpp"
#include "platform/ps4/game/NativeOneShotActivation.hpp"
#include "platform/ps4/game/NativeRuntime.hpp"
#include "platform/ps4/game/ProductionStartupPolicy.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/memory/NativeKernelRead.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"

#include <orbis/libkernel.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

extern "C" int winshipping_runtime_start_production();
extern "C" {
    __attribute__((visibility("default"))) std::atomic<std::uint32_t> winshipping_ps4_production_startup_status{static_cast<std::uint32_t>(Winshipping::Ps4::Game::ProductionStartupStatus::NotStarted)};
}

namespace {

using Winshipping::Ps4::Game::ProductionStartupStatus;
using Winshipping::Ps4::Ingame::NativeProductionGnmStatus;

constexpr Winshipping::Ps4::Game::ProductionStartupLimits StartupLimits{600u, 600u, 1200u, 100000u};
std::mutex workerMutex;
std::atomic<bool> stopRequested{false};
OrbisPthread worker{};
bool workerJoinable{};
bool unloading{};

void logRendererStatus(const char* stage) {
    const NativeProductionGnmStatus status = Winshipping::Ps4::Ingame::snapshotNativeProductionGnmStatus();
    Winshipping::Ps4::Game::debugLogf("winshipping PS4 production: %s armed=%u initial=%u completed=%u fault=%u reason=%u ready=%u pending=%u accepted=%llu retired=%llu no_surface=%llu busy=%llu ambiguous=%llu serial=%llu\n", stage, status.armed ? 1u : 0u, status.initialSubmissionReady ? 1u : 0u, status.coherentCompletionAvailable ? 1u : 0u, status.faulted ? 1u : 0u, static_cast<unsigned>(status.lastFaultReason), status.readySlots, status.pendingSlots, static_cast<unsigned long long>(status.accepted), static_cast<unsigned long long>(status.retired), static_cast<unsigned long long>(status.skippedNoSurface), static_cast<unsigned long long>(status.skippedBusy), static_cast<unsigned long long>(status.completionAmbiguous), static_cast<unsigned long long>(status.lastCompletionSerial));
}

class ProductionConsumerSource final : public Winshipping::Ps4::Game::NativeIngameConsumerSource {
    public:
    std::uint64_t sequence() const noexcept override { return Winshipping::Ps4::Ingame::snapshotNativeProductionGnmStatus().sequence; }
    Winshipping::Ps4::Game::NativeIngameConsumerStatus status() const noexcept override {
        const NativeProductionGnmStatus current = Winshipping::Ps4::Ingame::snapshotNativeProductionGnmStatus();
        return {current.armed, current.initialSubmissionReady, current.initialSubmissionReady, current.coherentCompletionAvailable, current.initialSubmissionReady};
    }
};

struct BootstrapContext {
    Winshipping::Ps4::NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, Winshipping::Ps4::readCurrentProcessSafely};
    std::string error;
    std::int32_t pid{};
    std::uint64_t imageBase{};
    int runtimeError{};
    std::uint32_t displayPolls{};
};

bool quickTarget(void* raw) {
    auto& context = *static_cast<BootstrapContext*>(raw);
    const auto target = Winshipping::Ps4::Game::quickExecutable(context.error);
    return target && (!context.pid || (target->pid == context.pid && target->imageBase == context.imageBase));
}

bool exactBuild(void* raw) {
    auto& context = *static_cast<BootstrapContext*>(raw);
    const auto target = Winshipping::Ps4::Game::guardedExecutable(context.memory, context.error);
    if (!target) return false;
    if (context.pid && (target->pid != context.pid || target->imageBase != context.imageBase)) return false;
    context.pid = target->pid;
    context.imageBase = target->imageBase;
    return true;
}

bool importsReady(void* raw) {
    auto& context = *static_cast<BootstrapContext*>(raw);
    using Winshipping::Ps4::Ingame::PassiveImport;
    struct RequiredImport {
        PassiveImport which;
        std::uint64_t callback;
    };
    const std::array<RequiredImport, 4> required{{{PassiveImport::VideoOutRegister, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_register)}, {PassiveImport::VideoOutUnregister, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_unregister)}, {PassiveImport::VideoOutClose, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_close)}, {PassiveImport::GnmSubmitAndFlip, reinterpret_cast<std::uint64_t>(&winshipping_ps4_integrated_gnm_submit)}}};
    for (const auto& import : required) {
        Winshipping::Ps4::Ingame::PassiveImportSnapshot snapshot{};
        if (!Winshipping::Ps4::Ingame::inspectNativePassiveImport(import.which, import.callback, snapshot) || snapshot.pid != context.pid || snapshot.imageBase != context.imageBase) return false;
    }
    return true;
}

bool stageFrame(void* raw) {
    auto& context = *static_cast<BootstrapContext*>(raw);
    if (sceKernelIsNeoMode() != 1) {
        context.error = "observed Neo compositor is unavailable";
        return false;
    }
    constexpr OverlayViewport viewport = Winshipping::Ps4::Game::EarlyMenuViewport;
    if (!Winshipping::Ps4::Game::configureNativeIngameFrameSink(viewport) || !Winshipping::Ps4::Game::configureNativeIngamePresenter(1u, 1u)) {
        context.error = "in-game mailbox or presenter configuration failed";
        return false;
    }
    std::vector<std::uint8_t> frame;
    if (!Winshipping::Ps4::Game::buildEarlyMenuFrame(frame, 1u, viewport) || !Winshipping::Ps4::Game::stageNativeIngameDiagnosticFrame(frame.data(), frame.size(), viewport)) {
        context.error = "initial menu frame could not be staged";
        return false;
    }
    return true;
}

bool activateRenderer(void* raw) {
    auto& context = *static_cast<BootstrapContext*>(raw);
    const auto ownership = Winshipping::Ps4::Game::retainNativeIngamePresenterForProcessLifetime();
    const auto* shader = winshipping_ps4_shader_bundle();
    if (!ownership || !shader) {
        context.error = "in-game presenter ownership or shader unavailable";
        return false;
    }
    Winshipping::Ps4::Game::NativeOneShotActivationRequest request{};
    request.ownership = ownership;
    request.verifiedGpuMode = Winshipping::Ps4::Ingame::GpuMode::Neo;
    request.shader = *shader;
    request.slot = 0u;
    request.descriptorPolicy = Winshipping::Ps4::Ingame::GnmDescriptorPolicy::ObservedNeoTarget;
    request.mode = Winshipping::Ps4::Game::NativeOneShotActivationMode::ProductionRing;
    request.productionRingSlots = 6u;
    const auto report = Winshipping::Ps4::Game::activateNativeIngameOneShotNative(request);
    if (!report) {
        Winshipping::Ps4::Game::debugLogf("winshipping PS4 production: activation error=%u resource=%u import=%u slots=%u\n", static_cast<unsigned>(report.error), static_cast<unsigned>(report.resourceError), static_cast<unsigned>(report.imports.error), report.imports.attemptedSlots);
        context.error = "GNM/VideoOut production activation failed";
        return false;
    }
    if (!Winshipping::Ps4::Game::bindNativeIngameConsumerEvidence(std::make_shared<ProductionConsumerSource>())) {
        context.error = "production consumer evidence could not be bound";
        return false;
    }
    logRendererStatus("activated");
    return true;
}

bool initialSubmissionReady(void* raw) {
    auto& context = *static_cast<BootstrapContext*>(raw);
    if (++context.displayPolls == 1u || context.displayPolls % 100u == 0u) logRendererStatus("waiting");
    return Winshipping::Ps4::Game::nativeIngameInitialDisplayReady();
}

bool startRuntime(void* raw) {
    auto& context = *static_cast<BootstrapContext*>(raw);
    Winshipping::Ps4::Game::closeNativeIngameFrame();
    context.runtimeError = winshipping_runtime_start_production();
    return context.runtimeError == 0;
}

bool cancelled(void*) { return stopRequested.load(std::memory_order_acquire); }

bool waitBeforeRetry(void*, std::uint32_t microseconds) {
    if (stopRequested.load(std::memory_order_acquire)) return false;
    sceKernelUsleep(microseconds);
    return !stopRequested.load(std::memory_order_acquire);
}

void reportStatus(void*, ProductionStartupStatus status) {
    winshipping_ps4_production_startup_status.store(static_cast<std::uint32_t>(status), std::memory_order_release);
    if (status != ProductionStartupStatus::NotStarted) Winshipping::Ps4::Game::debugLogf("winshipping PS4 production: startup stage=%u\n", static_cast<unsigned>(status));
}

void* startupThreadMain(void*) {
    try {
        BootstrapContext context;
        const Winshipping::Ps4::Game::ProductionStartupCallbacks callbacks{&context, quickTarget, exactBuild, importsReady, stageFrame, activateRenderer, initialSubmissionReady, startRuntime, cancelled, waitBeforeRetry, reportStatus};
        const ProductionStartupStatus result = Winshipping::Ps4::Game::runProductionStartup(callbacks, StartupLimits);
        if (result != ProductionStartupStatus::Running) Winshipping::Ps4::Game::closeNativeIngameFrame();
        Winshipping::Ps4::Game::debugLogf("winshipping PS4 production: startup status=%u runtime=%d detail=%s\n", static_cast<unsigned>(result), context.runtimeError, context.error.c_str());
        if (result == ProductionStartupStatus::Running) {
            bool faulted = false;
            for (std::uint32_t seconds = 0; !stopRequested.load(std::memory_order_acquire); ++seconds) {
                sceKernelUsleep(1000000u);
                if (stopRequested.load(std::memory_order_acquire)) break;
                const bool currentFault = Winshipping::Ps4::Ingame::snapshotNativeProductionGnmStatus().faulted;
                if (currentFault != faulted || (seconds + 1u) % 10u == 0u) logRendererStatus("running");
                faulted = currentFault;
            }
        }
    } catch (...) {
        Winshipping::Ps4::Game::closeNativeIngameFrame();
        reportStatus(nullptr, ProductionStartupStatus::ActivationFailed);
        sceKernelDebugOutText(0, "winshipping PS4 production: startup worker exception\n");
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
        reportStatus(nullptr, ProductionStartupStatus::NotStarted);
        if (scePthreadCreate(&worker, nullptr, startupThreadMain, nullptr, "winshipping-production") == 0) workerJoinable = true;
        else {
            reportStatus(nullptr, ProductionStartupStatus::WorkerStartFailed);
            sceKernelDebugOutText(0, "winshipping PS4 production: startup worker creation failed\n");
        }
    } catch (...) {
        reportStatus(nullptr, ProductionStartupStatus::WorkerStartFailed);
        sceKernelDebugOutText(0, "winshipping PS4 production: plugin load exception\n");
    }
    return 0;
}

extern "C" int winshipping_production_stop_for_unload() {
    std::lock_guard<std::mutex> lock(workerMutex);
    unloading = true;
    stopRequested.store(true, std::memory_order_release);
    if (!workerJoinable) return 0;
    if (scePthreadJoin(worker, nullptr) != 0) return -6;
    workerJoinable = false;
    return 0;
}
