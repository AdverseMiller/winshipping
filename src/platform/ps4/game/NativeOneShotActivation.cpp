#include "platform/ps4/game/NativeOneShotActivation.hpp"

#include "platform/ps4/display/ingame/GnmDescriptors.hpp"
#include "platform/ps4/display/ingame/GnmResourceOwner.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <memory>
#include <mutex>
#include <new>
#if defined(WINSHIPPING_PS4)
#include <orbis/libkernel.h>
#endif
#include <limits>
#include <chrono>
#include <utility>
#include <vector>

namespace Winshipping::Ps4::Game {
namespace {

struct ProcessLifetimeActivation {
    std::mutex mutex;
    bool attempted{};
    NativeIngamePresenterOwnership ownership{};
    std::shared_ptr<Ingame::VideoOutRegistrationTracker> registrations{};
    std::shared_ptr<Ingame::GnmResourceOwner> resources{};
    std::vector<Ingame::NativeIntegratedGnmFrameSet> burstFrames{};
    std::shared_ptr<Ingame::NativeIngameImportActivation> imports{};
    std::shared_ptr<Ingame::NativeFlipEventCompletion> flipCompletion{};
    std::vector<std::shared_ptr<Ingame::NativeFlipEventCompletion>> extraFlipCompletions{};
    NativeOneShotActivationReport report{};
};

ProcessLifetimeActivation activation;
#if defined(WINSHIPPING_PS4)
OrbisPthread completionWorker{};
constexpr std::uint32_t ProductionCompletionPollIntervalUs = 4000u;

void* productionCompletionWorker(void*) {
    for (;;) {
        Ingame::pollNativeProductionGnmCompletion();
        // Six presenter slots absorb several frames while this worker waits for flip retirement.
        sceKernelUsleep(ProductionCompletionPollIntervalUs);
    }
}
#endif

bool validOps(const NativeOneShotActivationOps& ops) {
    return ops.memory.allocateDirect && ops.memory.mapDirect && ops.memory.verifyGpuMapping && ops.memory.unmap && ops.memory.releaseDirect && ops.publish.verifyGpuMapping && ops.publish.flushGarlic && ops.imports.sameProcess && ops.imports.install && ops.imports.installed;
}

bool validRequest(const NativeOneShotActivationRequest& request) {
    const bool production = request.mode == NativeOneShotActivationMode::ProductionRing;
    if (request.mode != NativeOneShotActivationMode::Diagnostic && !production) return false;
    if (!request.shader.words || request.shader.wordCount < 64u || request.shader.wordCount > 4096u || !request.shader.resource1 || !request.shader.resource2 || request.slot >= 8u || !request.ownership.presenter->firstUseEligible()) return false;
    if (production) return request.verifiedGpuMode == Ingame::GpuMode::Neo && request.descriptorPolicy == Ingame::GnmDescriptorPolicy::ObservedNeoTarget && request.burstFrameCount == 1u && !request.burstDelaySeconds && request.productionRingSlots >= 4u && request.productionRingSlots <= 6u;
    return (request.verifiedGpuMode == Ingame::GpuMode::Base || request.verifiedGpuMode == Ingame::GpuMode::Neo) && (request.descriptorPolicy == Ingame::GnmDescriptorPolicy::Conservative || (request.descriptorPolicy == Ingame::GnmDescriptorPolicy::ObservedNeoTarget && request.verifiedGpuMode == Ingame::GpuMode::Neo)) && request.burstFrameCount >= 1u && request.burstFrameCount <= 180u && request.burstDelaySeconds <= 120u && (request.burstFrameCount > 1u ? request.verifiedGpuMode == Ingame::GpuMode::Neo && request.descriptorPolicy == Ingame::GnmDescriptorPolicy::ObservedNeoTarget : request.burstDelaySeconds == 0u);
}

bool withinBurstBudget(Ingame::GnmPresenterMemorySizes sizes, std::uint32_t count, std::size_t budgetBytes) {
    if (count == 1u) return true;
    std::array<Ingame::GnmMemoryRequest, Ingame::GnmPresenterMemoryCount> requests{};
    if (!Ingame::makeGnmPresenterMemoryRequests(sizes, requests)) return false;
    std::size_t bytes{};
    for (const auto& request : requests) {
        if (request.bytes > budgetBytes || request.bytes > std::numeric_limits<std::size_t>::max() - (Ingame::GnmMemoryPageBytes - 1u)) return false;
        const std::size_t rounded = (request.bytes + Ingame::GnmMemoryPageBytes - 1u) & ~(Ingame::GnmMemoryPageBytes - 1u);
        if (rounded > budgetBytes - bytes) return false;
        bytes += rounded;
    }
    return bytes && count <= budgetBytes / bytes;
}

void releaseUnsubmittedPool(NativeOneShotActivationReport& report) {
    const auto note = [&](Ingame::GnmMemoryError result) {
        if (result != Ingame::GnmMemoryError::None && result != Ingame::GnmMemoryError::NotAllocated && result != Ingame::GnmMemoryError::LifetimePinned) report.resourceError = Ingame::GnmMemoryError::CleanupIncomplete;
    };
    if (activation.resources && !activation.resources->processLifetimePinned()) note(activation.resources->releaseUnsubmitted());
    for (const auto& frame : activation.burstFrames) {
        if (frame.owner && !frame.owner->processLifetimePinned()) note(frame.owner->releaseUnsubmitted());
    }
}

bool distinctPoolRanges() {
    struct Range { std::uint64_t address; std::uint64_t bytes; };
    std::vector<Range> ranges;
    ranges.reserve((activation.burstFrames.size() + 1u) * Ingame::GnmPresenterMemoryCount);
    const auto check = [&](const std::shared_ptr<Ingame::GnmResourceOwner>& owner) {
        const auto resources = owner->resources();
        const std::array<const Ingame::GnmMemoryLease*, Ingame::GnmPresenterMemoryCount> leases{{resources.pixels, resources.shader, resources.table, resources.fence, resources.commands}};
        for (const auto* lease : leases) {
            if (!lease) return false;
            const auto view = lease->view();
            if (!view.gpuAddress || !view.usableBytes || view.gpuAddress >= (1ull << 48) || view.usableBytes > (1ull << 48) - view.gpuAddress) return false;
            for (const auto& range : ranges) {
                if (view.gpuAddress < range.address + range.bytes && range.address < view.gpuAddress + view.usableBytes) return false;
            }
            ranges.push_back({view.gpuAddress, view.usableBytes});
        }
        return true;
    };
    if (!check(activation.resources)) return false;
    for (const auto& frame : activation.burstFrames) {
        if (!frame.owner || !check(frame.owner)) return false;
    }
    return true;
}

bool stagedFrame(const NativeIngamePresenterOwnership& ownership, WinshippingPs4RasterHeader& header, std::uint64_t& generation, std::uint64_t& revision) {
    Ingame::FrameSnapshot frame{};
    if (!ownership.mailbox->trySnapshot(frame) || !frame.active || !frame.frame || !frame.viewport) return false;
    if (winshipping_ps4_validate_raster_frame(frame.frame->data(), frame.frame->size(), 0, &header) != WINSHIPPING_PS4_RASTER_NONE || !header.pixelBytes) return false;
    if (header.viewportWidth != frame.viewport.width || header.viewportHeight != frame.viewport.height) return false;
    generation = frame.generation;
    revision = frame.revision;
    return true;
}

NativeOneShotActivationReport finish(NativeOneShotActivationReport report) {
    report.ownerPinned = activation.resources && activation.resources->processLifetimePinned();
    activation.report = report;
    return report;
}

}

NativeOneShotActivationReport activateNativeIngameOneShot(const NativeOneShotActivationRequest& request, NativeOneShotActivationOps ops) {
    std::lock_guard<std::mutex> lock(activation.mutex);
    if (activation.attempted) {
        NativeOneShotActivationReport report = activation.report;
        report.error = NativeOneShotActivationError::AlreadyAttempted;
        return report;
    }
    activation.attempted = true;
    NativeOneShotActivationReport report{};
    if (!request.ownership) { report.error = NativeOneShotActivationError::InvalidOwnership; return finish(report); }
    activation.ownership = request.ownership;
    WinshippingPs4RasterHeader header{};
    std::uint64_t stagedGeneration{};
    std::uint64_t stagedRevision{};
    if (!stagedFrame(activation.ownership, header, stagedGeneration, stagedRevision)) { report.error = NativeOneShotActivationError::MissingStagedFrame; return finish(report); }
    report.stagedFrameSequence = header.sequence;
    if (!validRequest(request) || !validOps(ops)) { report.error = NativeOneShotActivationError::InvalidRequest; return finish(report); }
    const bool production = request.mode == NativeOneShotActivationMode::ProductionRing;
    const std::uint32_t frameCount = production ? request.productionRingSlots : request.burstFrameCount;
    const std::size_t pixelCapacity = production ? 1920u * 1080u * 4u : header.pixelBytes;
    const std::size_t budgetBytes = (production ? 64u : 16u) * 1024u * 1024u;
    const Ingame::GnmPresenterMemorySizes sizes{pixelCapacity, static_cast<std::size_t>(request.shader.wordCount) * sizeof(std::uint32_t), sizeof(Ingame::GnmShaderTable), Ingame::GnmMemoryPageBytes};
    if ((production && (header.viewportWidth != 1920u || header.viewportHeight != 1080u)) || !withinBurstBudget(sizes, frameCount, budgetBytes)) { report.error = NativeOneShotActivationError::InvalidRequest; return finish(report); }
    const auto allocationStarted = std::chrono::steady_clock::now();
    try {
        activation.registrations = std::make_shared<Ingame::VideoOutRegistrationTracker>();
        activation.resources = std::make_shared<Ingame::GnmResourceOwner>(ops.memory, ops.publish);
        if (production) {
            activation.flipCompletion = std::make_shared<Ingame::NativeFlipEventCompletion>();
            activation.extraFlipCompletions.reserve(frameCount - 1u);
            for (std::uint32_t index = 1u; index < frameCount; ++index) activation.extraFlipCompletions.push_back(std::make_shared<Ingame::NativeFlipEventCompletion>());
        }
    } catch (const std::bad_alloc&) {
        report.error = NativeOneShotActivationError::ResourceAcquireFailed;
        report.resourceError = Ingame::GnmMemoryError::AllocationFailed;
        return finish(report);
    }
    report.resourceError = activation.resources->acquire(sizes);
    if (report.resourceError != Ingame::GnmMemoryError::None) { report.error = NativeOneShotActivationError::ResourceAcquireFailed; releaseUnsubmittedPool(report); return finish(report); }
    if (frameCount > 1u && std::chrono::steady_clock::now() - allocationStarted > std::chrono::seconds(production ? 10 : 3)) { report.error = NativeOneShotActivationError::ResourceAcquireFailed; report.resourceError = Ingame::GnmMemoryError::AllocationFailed; releaseUnsubmittedPool(report); return finish(report); }
    try {
        activation.burstFrames.reserve(frameCount - 1u);
        for (std::uint32_t index = 1u; index < frameCount; ++index) {
            Ingame::NativeIntegratedGnmFrameSet frame{};
            frame.presenter = std::make_shared<Ingame::GnmFramePresenter>(*activation.ownership.mailbox, 1u, index + 1u);
            frame.owner = std::make_shared<Ingame::GnmResourceOwner>(ops.memory, ops.publish);
            activation.burstFrames.push_back(std::move(frame));
            report.resourceError = activation.burstFrames.back().owner->acquire(sizes);
            if (report.resourceError != Ingame::GnmMemoryError::None) { report.error = NativeOneShotActivationError::ResourceAcquireFailed; releaseUnsubmittedPool(report); return finish(report); }
            if (std::chrono::steady_clock::now() - allocationStarted > std::chrono::seconds(production ? 10 : 3)) { report.error = NativeOneShotActivationError::ResourceAcquireFailed; report.resourceError = Ingame::GnmMemoryError::AllocationFailed; releaseUnsubmittedPool(report); return finish(report); }
        }
        if (!distinctPoolRanges()) { report.error = NativeOneShotActivationError::ResourceAcquireFailed; report.resourceError = Ingame::GnmMemoryError::MappingUnverified; releaseUnsubmittedPool(report); return finish(report); }
    } catch (const std::bad_alloc&) {
        report.error = NativeOneShotActivationError::ResourceAcquireFailed;
        report.resourceError = Ingame::GnmMemoryError::AllocationFailed;
        releaseUnsubmittedPool(report);
        return finish(report);
    }
    Ingame::NativePassiveVideoOutImports videoOut{};
    try { activation.imports = Ingame::NativeIngameImportActivation::create(request.verifiedGpuMode, activation.registrations, ops.imports, videoOut); }
    catch (const std::bad_alloc&) { activation.imports.reset(); }
    if (!activation.imports) {
        report.error = NativeOneShotActivationError::VideoOutPreparationFailed;
        releaseUnsubmittedPool(report);
        return finish(report);
    }
    Ingame::NativeIntegratedGnmSetup setup{};
    setup.mailbox = activation.ownership.mailbox;
    setup.registrations = activation.registrations;
    setup.presenter = activation.ownership.presenter;
    setup.owner = activation.resources;
    setup.shader = request.shader;
    setup.slot = request.slot;
    setup.mode = production ? Ingame::NativeIntegratedGnmMode::ProductionRing : frameCount == 1u ? Ingame::NativeIntegratedGnmMode::ExistingGameTerminalOnce : Ingame::NativeIntegratedGnmMode::ExistingGameTerminalBurst;
    setup.descriptorPolicy = request.descriptorPolicy;
    if (production) { setup.productionFlip = activation.flipCompletion; setup.productionFlipOps = ops.flipEvents; }
    try { setup.burstFrames = activation.burstFrames; if (production) setup.productionExtraFlips = activation.extraFlipCompletions; }
    catch (const std::bad_alloc&) { report.error = NativeOneShotActivationError::ResourceAcquireFailed; report.resourceError = Ingame::GnmMemoryError::AllocationFailed; releaseUnsubmittedPool(report); return finish(report); }
    setup.burstDelaySeconds = request.burstDelaySeconds;
    Ingame::PassiveImportSnapshot gnm{};
    if (!activation.imports->prepareAndBindGnm(setup, gnm)) {
        report.error = NativeOneShotActivationError::GnmPreparationFailed;
        releaseUnsubmittedPool(report);
        return finish(report);
    }
    report.gnmPrepared = true;
    WinshippingPs4RasterHeader currentHeader{};
    std::uint64_t currentGeneration{};
    std::uint64_t currentRevision{};
    if (!stagedFrame(activation.ownership, currentHeader, currentGeneration, currentRevision) || currentGeneration != stagedGeneration || currentRevision != stagedRevision || currentHeader.sequence != header.sequence) { report.error = NativeOneShotActivationError::StagedFrameChanged; return finish(report); }
    report.imports = activation.imports->installOnce();
    if (!report.imports) { report.error = NativeOneShotActivationError::ImportInstallationFailed; return finish(report); }
    if (production) {
#if defined(WINSHIPPING_PS4)
        if (scePthreadCreate(&completionWorker, nullptr, productionCompletionWorker, nullptr, "winshipping-flip") != 0) { report.error = NativeOneShotActivationError::CompletionThreadFailed; return finish(report); }
#endif
    }
    report.error = NativeOneShotActivationError::None;
    return finish(report);
}

NativeOneShotActivationReport snapshotNativeIngameOneShotActivation() {
    std::lock_guard<std::mutex> lock(activation.mutex);
    return activation.report;
}

}
