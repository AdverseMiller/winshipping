#include "platform/ps4/display/ingame/GnmSubmitAdapter.hpp"
#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t UserAddressLimit = 1ull << 48;
constexpr std::uint32_t MaximumSuffixWords = 128u;

struct ReentryLease {
    GnmSubmitReentryGuard* guard{};
    ~ReentryLease() { if (guard) guard->entered.clear(std::memory_order_release); }
};

struct ModifiedSubmitLease {
    VideoOutRegistrationTracker* registrations{};
    const VideoOutRegistrationTracker::LifecycleLease* lifecycle{};
    ~ModifiedSubmitLease() { if (registrations && lifecycle) registrations->endModifiedSubmit(*lifecycle); }
};

bool validCpuRange(const void* address, std::size_t bytes) {
    const std::uint64_t first = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(address));
    return first >= 0x10000u && first < UserAddressLimit && bytes && bytes <= UserAddressLimit - first;
}

bool protectedRead(const GnmSubmitReadOps& reads, const void* source, void* destination, std::size_t bytes) { return reads.read && destination && validCpuRange(source, bytes) && reads.read(reads.context, source, destination, bytes); }

bool readableCommand(const GnmSubmitReadOps& reads, const void* source, std::uint32_t bytes, bool optional) {
    if (!bytes) return optional;
    if ((reinterpret_cast<std::uintptr_t>(source) & 3u) || (bytes & 3u) || bytes > MaximumIntegratedCommandBytes || !validCpuRange(source, bytes)) return false;
    return reads.readable(reads.context, source, bytes);
}

void recordStage(const GnmSubmitAdapterRequest& request, GnmSubmitAdapterStage stage) { if (request.diagnostic) request.diagnostic->stage = stage; }

GnmSubmitAdapterResult passThrough(const GnmSubmitAdapterRequest& request, GnmSubmitAdapterStage stage, GnmSubmitAdapterPath path = GnmSubmitAdapterPath::PassThrough, const GnmPreparedPresent& prepared = {}) {
    recordStage(request, stage);
    const bool retained = path == GnmSubmitAdapterPath::PassThroughWithRetainedTicket;
    return {request.original.call(request.original.context, request.call), path, prepared, retained};
}

GnmSubmitAdapterResult cancelAndPassThrough(const GnmSubmitAdapterRequest& request, const GnmPreparedPresent& prepared, GnmSubmitAdapterStage stage) {
    if (request.presenter->cancelUnsubmitted(prepared)) return passThrough(request, stage);
    return passThrough(request, stage, GnmSubmitAdapterPath::PassThroughWithRetainedTicket, prepared);
}

}

GnmSubmitAdapterResult submitIntegratedGnm(const GnmSubmitAdapterRequest& request) {
    if (!request.original.call) { recordStage(request, GnmSubmitAdapterStage::MissingOriginal); return {-1, GnmSubmitAdapterPath::MissingOriginal, {}, false}; }
    if (!request.reentry || request.reentry->entered.test_and_set(std::memory_order_acquire)) return passThrough(request, GnmSubmitAdapterStage::ReentryGuard);
    const ReentryLease reentry{request.reentry};
    const GnmSubmitCall& call = request.call;
    const bool terminalRequested = request.terminalFence.address || request.terminalFence.token;
    const bool anyTerminalOps = request.terminalOps.arm || request.terminalOps.cancelBeforeAttempt || request.terminalOps.markSubmissionAttempted || request.terminalOps.markOriginalReturned;
    if (request.allowRetiredExistingTail && !request.requireExistingTerminalTail) return passThrough(request, GnmSubmitAdapterStage::TerminalConfiguration);
    if (request.requireExistingTerminalTail && (terminalRequested || anyTerminalOps || request.observationOps.begin || request.observationOps.afterOriginal)) return passThrough(request, GnmSubmitAdapterStage::TerminalConfiguration);
    if (terminalRequested != anyTerminalOps || (terminalRequested && (!request.terminalOps.arm || !request.terminalOps.cancelBeforeAttempt || !request.terminalOps.markSubmissionAttempted || !request.terminalOps.markOriginalReturned))) return passThrough(request, GnmSubmitAdapterStage::TerminalConfiguration);
    const bool anyObservationOps = request.observationOps.begin || request.observationOps.afterOriginal;
    if (anyObservationOps && (!terminalRequested || !request.observationOps.begin || !request.observationOps.afterOriginal)) return passThrough(request, GnmSubmitAdapterStage::TerminalConfiguration);
    if (!request.attempt.markAttempted || !request.reads.read || !request.reads.readable || !request.registrations || !request.presenter || !call.count || call.count > MaximumIntegratedBuffers || !call.direct || !call.directBytes || ((call.compute == nullptr) != (call.computeBytes == nullptr))) return passThrough(request, GnmSubmitAdapterStage::InvalidCall);
    if (request.requireExistingTerminalTail) {
        if (!request.attempt.firstUseEligible || !request.attempt.firstUseEligible(request.attempt.context)) return passThrough(request, GnmSubmitAdapterStage::FirstUseRejected);
        if (!request.allowRetiredExistingTail && (request.completedGpuSerial || request.completedGpuSerialVerified || !request.presenter->firstUseEligible())) return passThrough(request, GnmSubmitAdapterStage::FirstUseRejected);
        if (request.allowRetiredExistingTail && !(request.presenter->firstUseEligible() ? !request.completedGpuSerial && !request.completedGpuSerialVerified : request.completedGpuSerial && request.completedGpuSerialVerified && request.presenter->allRetired())) return passThrough(request, GnmSubmitAdapterStage::FirstUseRejected);
    } else if (!request.completedGpuSerialVerified) return passThrough(request, GnmSubmitAdapterStage::FirstUseRejected);
    auto lifecycle = request.registrations->tryLockSubmission();
    if (!lifecycle.owns_lock()) return passThrough(request, GnmSubmitAdapterStage::SubmissionBusy);
    const auto passOriginal = [&](GnmSubmitAdapterStage stage) { lifecycle.unlock(); return passThrough(request, stage); };
    const auto cancelAndPassOriginal = [&](const GnmPreparedPresent& prepared, GnmSubmitAdapterStage stage) { lifecycle.unlock(); return cancelAndPassThrough(request, prepared, stage); };
    const auto retainAndPassOriginal = [&](const GnmPreparedPresent& prepared, GnmSubmitAdapterStage stage) { lifecycle.unlock(); return passThrough(request, stage, GnmSubmitAdapterPath::PassThroughWithRetainedTicket, prepared); };
    const auto cancelArmedAndPassOriginal = [&](const GnmPreparedPresent& prepared, GnmSubmitAdapterStage stage) {
        if (!request.terminalOps.cancelBeforeAttempt(request.terminalOps.context)) return retainAndPassOriginal(prepared, stage);
        return cancelAndPassOriginal(prepared, stage);
    };

    RegisteredSurface surface{};
    if (!request.registrations->trySnapshot(call.handle, call.index, surface)) return passOriginal(GnmSubmitAdapterStage::SurfaceUnavailable);
    std::array<void*, MaximumIntegratedBuffers> directPointers{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> directSizes{};
    std::array<void*, MaximumIntegratedBuffers> computePointers{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> computeSizes{};
    const std::size_t pointerBytes = static_cast<std::size_t>(call.count) * sizeof(void*);
    const std::size_t sizeBytes = static_cast<std::size_t>(call.count) * sizeof(std::uint32_t);
    if (!protectedRead(request.reads, call.direct, directPointers.data(), pointerBytes) || !protectedRead(request.reads, call.directBytes, directSizes.data(), sizeBytes)) return passOriginal(GnmSubmitAdapterStage::DirectArrayRead);
    if (call.compute && (!protectedRead(request.reads, call.compute, computePointers.data(), pointerBytes) || !protectedRead(request.reads, call.computeBytes, computeSizes.data(), sizeBytes))) return passOriginal(GnmSubmitAdapterStage::ComputeArrayRead);
    const std::uint32_t lastBytes = directSizes[call.count - 1u];
    if (lastBytes < 64u * sizeof(std::uint32_t) || lastBytes > MaximumIntegratedCommandBytes || (lastBytes & 3u) || !validCpuRange(directPointers[call.count - 1u], lastBytes)) return passOriginal(GnmSubmitAdapterStage::InvalidDirectBuffer);

    std::array<GnmCommandView, MaximumIntegratedBuffers> direct{};
    std::array<GnmCommandView, MaximumIntegratedBuffers> compute{};
    for (std::uint32_t index = 0; index < call.count; ++index) {
        if (!readableCommand(request.reads, directPointers[index], directSizes[index], false)) return passOriginal(GnmSubmitAdapterStage::DirectBufferUnreadable);
        if (call.compute && !readableCommand(request.reads, computePointers[index], computeSizes[index], true)) return passOriginal(GnmSubmitAdapterStage::ComputeBufferUnreadable);
        direct[index] = {static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(directPointers[index])), directSizes[index]};
        if (call.compute) compute[index] = {static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(computePointers[index])), computeSizes[index]};
    }
    const std::uint32_t suffixWords = std::min(lastBytes / static_cast<std::uint32_t>(sizeof(std::uint32_t)), MaximumSuffixWords);
    const std::size_t suffixBytes = static_cast<std::size_t>(suffixWords) * sizeof(std::uint32_t);
    const std::uintptr_t suffixAddress = reinterpret_cast<std::uintptr_t>(directPointers[call.count - 1u]) + lastBytes - suffixBytes;
    std::array<std::uint32_t, MaximumSuffixWords> suffix{};
    if (!protectedRead(request.reads, reinterpret_cast<const void*>(suffixAddress), suffix.data(), suffixBytes)) return passOriginal(GnmSubmitAdapterStage::SuffixRead);
    if (request.requireExistingTerminalTail) {
        std::array<std::uint32_t, MaximumSuffixWords> confirmed{};
        if (!protectedRead(request.reads, reinterpret_cast<const void*>(suffixAddress), confirmed.data(), suffixBytes) || std::memcmp(suffix.data(), confirmed.data(), suffixBytes) != 0) return passOriginal(GnmSubmitAdapterStage::ExistingTailUnstable);
        const GnmExistingTerminalResult existing = inspectExistingGnmTerminalTail(suffix.data(), suffixWords);
        if (request.diagnostic) request.diagnostic->tailError = existing.error;
        if (!existing) return passOriginal(GnmSubmitAdapterStage::ExistingTailRejected);
    }

    GnmPresentRequest present{};
    present.surface = surface;
    present.submission = {call.handle, call.index, surface.generation, request.completedGpuSerial, true};
    present.game = {direct.data(), call.compute ? compute.data() : nullptr, call.count, suffix.data(), suffixWords, surface.pixelFormat, 0u, 0u};
    present.resources = request.resources;
    present.writes = request.writes;
    present.clock = request.clock;
    present.shader = request.shader;
    present.slot = request.slot;
    present.flipArg = static_cast<std::uint64_t>(call.flipArg);
    present.terminalFence = request.terminalFence;
    present.descriptorPolicy = request.descriptorPolicy;
    present.reusePublishedPixels = request.reusePublishedPixels;
    const GnmFramePresentResult prepared = request.presenter->prepare(present);
    if (request.diagnostic) {
        request.diagnostic->presenterError = prepared.error;
        request.diagnostic->frameError = prepared.frameError;
        request.diagnostic->overlayError = prepared.overlayError;
        request.diagnostic->compositorError = static_cast<std::uint8_t>(prepared.compositorError);
        request.diagnostic->slotError = static_cast<std::uint8_t>(prepared.slotError);
    }
    if (!prepared) return passOriginal(GnmSubmitAdapterStage::PresenterRejected);
    if (!request.registrations->stillCurrent(surface) || !request.presenter->stillCurrent(prepared.prepared)) return cancelAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::SurfaceChanged);
    if (terminalRequested) {
        GnmCompletionBinding binding{prepared.prepared.completionIdentity, request.terminalFence.address, request.terminalFence.token, 0u};
        if (!request.terminalOps.arm(request.terminalOps.context, binding)) return cancelAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::TerminalArmRejected);
        if (!sameGnmCompletionIdentity(binding.identity, prepared.prepared.completionIdentity) || binding.terminalFenceAddress != request.terminalFence.address || binding.terminalToken != request.terminalFence.token || binding.preSubmitFenceValue == binding.terminalToken) return cancelArmedAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::TerminalBindingRejected);
        if (anyObservationOps && !request.observationOps.begin(request.observationOps.context, binding, request.resources.commands->view())) return cancelArmedAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::TerminalObservationRejected);
    }
    const GnmIntegratedPacket& packet = prepared.prepared.packet;
    std::array<void*, MaximumIntegratedBuffers> modifiedDirect{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> modifiedDirectBytes{};
    std::array<void*, MaximumIntegratedBuffers> modifiedCompute{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> modifiedComputeBytes{};
    for (std::uint32_t index = 0; index < packet.count; ++index) {
        modifiedDirect[index] = reinterpret_cast<void*>(static_cast<std::uintptr_t>(packet.directAddresses[index]));
        modifiedDirectBytes[index] = packet.directBytes[index];
        modifiedCompute[index] = reinterpret_cast<void*>(static_cast<std::uintptr_t>(packet.computeAddresses[index]));
        modifiedComputeBytes[index] = packet.computeBytes[index];
    }
    GnmSubmitCall modified = call;
    modified.count = packet.count;
    modified.direct = modifiedDirect.data();
    modified.directBytes = modifiedDirectBytes.data();
    modified.compute = packet.hasComputeArrays ? modifiedCompute.data() : nullptr;
    modified.computeBytes = packet.hasComputeArrays ? modifiedComputeBytes.data() : nullptr;
    if (terminalRequested && (!request.registrations->stillCurrent(surface) || !request.presenter->stillCurrent(prepared.prepared))) return cancelArmedAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::TerminalRecheckRejected);
    if (terminalRequested && !request.terminalOps.markSubmissionAttempted(request.terminalOps.context)) return retainAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::TerminalAttemptRejected);
    if (request.allowRetiredExistingTail && (!request.attempt.firstUseEligible || !request.attempt.firstUseEligible(request.attempt.context))) return cancelAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::FirstUseRejected);
    if (!request.presenter->markSubmissionAttempted(prepared.prepared)) return terminalRequested ? retainAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::PresenterAttemptRejected) : cancelAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::PresenterAttemptRejected);
    if (!request.attempt.markAttempted(request.attempt.context, request.resources, prepared.prepared)) return retainAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::OwnerAttemptRejected);
    if (!request.registrations->beginModifiedSubmit(lifecycle)) return retainAndPassOriginal(prepared.prepared, GnmSubmitAdapterStage::TrackerAttemptRejected);
    std::int32_t originalResult{};
    {
        const ModifiedSubmitLease modifiedLease{request.registrations, &lifecycle};
        originalResult = request.original.call(request.original.context, modified);
    }
    if (terminalRequested) {
        const bool returned = request.terminalOps.markOriginalReturned(request.terminalOps.context, originalResult >= 0);
        if (anyObservationOps) request.observationOps.afterOriginal(request.observationOps.context, originalResult >= 0 && returned);
    }
    recordStage(request, GnmSubmitAdapterStage::Rewritten);
    return {originalResult, GnmSubmitAdapterPath::Rewritten, prepared.prepared, true};
}

}
