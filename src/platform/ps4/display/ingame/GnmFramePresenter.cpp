#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"

#include "platform/ps4/transport/RasterWire.h"

#include <cstring>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t GpuAddressLimit = 1ull << 48;

GnmFramePresentResult fail(GnmFramePresentError error, FramePlanHandoffError frameError = FramePlanHandoffError::None, GnmSlotError slotError = GnmSlotError::None, GnmIntegratedOverlayError overlayError = GnmIntegratedOverlayError::None, PlanError compositorError = PlanError::None) { return {{}, error, frameError, slotError, overlayError, compositorError}; }

bool validView(const GnmMemoryView& view, std::size_t requiredBytes) { return view.cpuAddress && view.gpuAddress >= 0x10000u && view.gpuAddress < GpuAddressLimit && view.requestedBytes >= requiredBytes && view.usableBytes >= view.requestedBytes && view.usableBytes <= GpuAddressLimit - view.gpuAddress; }

bool overlaps(std::uint64_t firstAddress, std::uint64_t firstBytes, std::uint64_t secondAddress, std::uint64_t secondBytes) {
    if (!firstBytes || !secondBytes) return false;
    if (firstAddress <= secondAddress) return secondAddress - firstAddress < firstBytes;
    return firstAddress - secondAddress < secondBytes;
}

void increment(std::uint64_t& count) { if (count != std::numeric_limits<std::uint64_t>::max()) ++count; }

}

GnmFramePresenter::GnmFramePresenter(const FrameMailbox& mailbox, std::uint32_t slotCount, std::uint32_t generation) : mailbox_(mailbox), slots_(slotCount, generation) {}

bool GnmFramePresenter::owns(const GnmPreparedPresent& prepared) const {
    if (prepared.ticket.slot >= pending_.size()) return false;
    const Pending& pending = pending_[prepared.ticket.slot];
    if (!pending.ticket.sequence || pending.ticket.slot != prepared.ticket.slot || pending.ticket.sequence != prepared.ticket.sequence || pending.ticket.generation != prepared.ticket.generation || pending.frame.mailboxGeneration != prepared.frame.mailboxGeneration || pending.frame.mailboxRevision != prepared.frame.mailboxRevision || !sameGnmCompletionIdentity(pending.completionIdentity, prepared.completionIdentity)) return false;
    GnmCompletionIdentity presented = prepared.completionIdentity;
    presented.ticket = prepared.ticket;
    presented.packet = prepared.packet;
    presented.frameSequence = prepared.frame.plan.plan.frameSequence;
    if (!sameGnmCompletionIdentity(pending.completionIdentity, presented)) return false;
    for (std::size_t index = 0; index < pending.resources.size(); ++index) {
        if (pending.resources[index].address != prepared.resourceAddresses[index]) return false;
    }
    return pending.terminalFence.address == prepared.terminalFence.address && pending.terminalFence.token == prepared.terminalFence.token;
}

bool GnmFramePresenter::resourcesBusy(const std::array<Range, 5>& resources) const {
    for (const Pending& pending : pending_) {
        if (!pending.ticket.sequence) continue;
        for (const Range& current : resources) {
            for (const Range& active : pending.resources) {
                if (overlaps(current.address, current.bytes, active.address, active.bytes)) return true;
            }
        }
    }
    return false;
}

GnmFramePresentResult GnmFramePresenter::prepare(const GnmPresentRequest& request) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) {
        lockBusySkipped_.fetch_add(1u, std::memory_order_relaxed);
        return fail(GnmFramePresentError::Busy);
    }
    const std::uint64_t started = request.clock.nowNs ? request.clock.nowNs(request.clock.context) : 0u;
    const auto complete = [&](GnmFramePresentResult result) {
        increment(metrics_.attempts);
        if (result) increment(metrics_.prepared);
        else increment(metrics_.skipped[static_cast<std::size_t>(result.error)]);
        if (request.clock.nowNs) {
            const std::uint64_t ended = request.clock.nowNs(request.clock.context);
            if (ended >= started) {
                const std::uint64_t elapsed = ended - started;
                increment(metrics_.timedSamples);
                metrics_.lastPrepareNs = elapsed;
                if (elapsed > metrics_.peakPrepareNs) metrics_.peakPrepareNs = elapsed;
            }
        }
        return result;
    };
    if (!request.resources.pixels || !request.resources.shader || !request.resources.table || !request.resources.fence || !request.resources.commands || !request.writes.publish || !request.game.direct || !request.game.finalDirectSuffix || !request.game.count || request.game.count > MaximumIntegratedBuffers || request.game.overlayWords || request.game.overlayCapacityWords || request.game.surfaceFormat != request.surface.pixelFormat) return complete(fail(GnmFramePresentError::InvalidRequest));

    FrameSnapshot snapshot;
    if (!mailbox_.trySnapshot(snapshot)) return complete(fail(GnmFramePresentError::Busy));
    if (!snapshot.active || !snapshot.frame) return complete(fail(GnmFramePresentError::NoFrame));
    WinshippingPs4RasterHeader header{};
    if (winshipping_ps4_validate_raster_frame(snapshot.frame->data(), snapshot.frame->size(), 0, &header) != WINSHIPPING_PS4_RASTER_NONE) return complete(fail(GnmFramePresentError::InvalidFrame));
    if (!header.pixelBytes) return complete(fail(GnmFramePresentError::NoFrame));
    if (!request.shader.words || request.shader.wordCount < 64u || request.shader.wordCount > 4096u || !request.shader.resource1 || !request.shader.resource2) return complete(fail(GnmFramePresentError::InvalidShader));

    const std::array<GnmMemoryView, 5> views{{request.resources.pixels->view(), request.resources.shader->view(), request.resources.table->view(), request.resources.fence->view(), request.resources.commands->view()}};
    const std::size_t shaderBytes = static_cast<std::size_t>(request.shader.wordCount) * sizeof(std::uint32_t);
    if (!validView(views[0], header.pixelBytes) || !validView(views[1], shaderBytes) || !validView(views[2], sizeof(GnmShaderTable)) || !validView(views[3], 16u) || !validView(views[4], 4u)) return complete(fail(GnmFramePresentError::InvalidResources));
    if (!request.surface.address || request.surface.address >= GpuAddressLimit || !request.surface.allocationBytes || request.surface.allocationBytes > GpuAddressLimit - request.surface.address) return complete(fail(GnmFramePresentError::InvalidResources));
    const bool terminalRequested = request.terminalFence.address || request.terminalFence.token;
    if (terminalRequested && (request.terminalFence.address < 0x10000u || request.terminalFence.address >= GpuAddressLimit || (request.terminalFence.address & 7u) || request.terminalFence.address > GpuAddressLimit - sizeof(std::uint32_t) || !request.terminalFence.token)) return complete(fail(GnmFramePresentError::InvalidRequest));
    std::array<Range, 5> resources{};
    for (std::size_t index = 0; index < views.size(); ++index) resources[index] = {views[index].gpuAddress, views[index].usableBytes};
    for (std::size_t first = 0; first < resources.size(); ++first) {
        if (overlaps(resources[first].address, resources[first].bytes, request.surface.address, request.surface.allocationBytes)) return complete(fail(GnmFramePresentError::InvalidResources));
        for (std::size_t second = first + 1u; second < resources.size(); ++second) {
            if (overlaps(resources[first].address, resources[first].bytes, resources[second].address, resources[second].bytes)) return complete(fail(GnmFramePresentError::InvalidResources));
        }
    }
    if (terminalRequested) {
        if (overlaps(request.terminalFence.address, sizeof(std::uint32_t), request.surface.address, request.surface.allocationBytes)) return complete(fail(GnmFramePresentError::InvalidResources));
        for (const Range& resource : resources) {
            if (overlaps(request.terminalFence.address, sizeof(std::uint32_t), resource.address, resource.bytes)) return complete(fail(GnmFramePresentError::InvalidResources));
        }
    }
    if (resourcesBusy(resources)) return complete(fail(GnmFramePresentError::ResourceBusy));
    for (std::uint32_t index = 0; index < request.game.count; ++index) {
        for (const Range& resource : resources) {
            if (overlaps(resource.address, resource.bytes, request.game.direct[index].address, request.game.direct[index].byteCount)) return complete(fail(GnmFramePresentError::InvalidResources));
            if (request.game.compute && overlaps(resource.address, resource.bytes, request.game.compute[index].address, request.game.compute[index].byteCount)) return complete(fail(GnmFramePresentError::InvalidResources));
        }
    }

    const UploadedFrame uploaded{{views[0].gpuAddress, views[0].usableBytes, 0u, header.sequence}, snapshot.generation, snapshot.revision};
    const FramePlanHandoffResult frame = preparePinnedFramePlan(mailbox_, snapshot, request.surface, request.submission, uploaded, request.descriptorPolicy);
    if (!frame) return complete(fail(frame.error == FramePlanHandoffError::Busy ? GnmFramePresentError::Busy : GnmFramePresentError::FramePlanRejected, frame.error, GnmSlotError::None, GnmIntegratedOverlayError::None, frame.error == FramePlanHandoffError::PlanRejected ? frame.plan.error : PlanError::None));

    const GnmSlotResult reserved = slots_.reserve(request.slot);
    if (!reserved) return complete(fail(GnmFramePresentError::SlotUnavailable, FramePlanHandoffError::None, reserved.error));
    const GnmSlotTicket ticket = reserved.ticket;
    GnmPm4Input body{};
    body.submissionPath = GnmSubmissionPath::IntegratedSubmitAndFlip;
    body.destinationAddress = request.surface.address;
    body.destinationBytes = request.surface.allocationBytes;
    body.shaderAddress = views[1].gpuAddress;
    body.shaderBytes = views[1].usableBytes;
    body.tableAddress = views[2].gpuAddress;
    body.tableBytes = views[2].usableBytes;
    body.fenceAddress = views[3].gpuAddress;
    body.fenceBytes = views[3].usableBytes;
    body.ticket = ticket;
    body.dispatchGroupsX = frame.plan.plan.dispatchGroupsX;
    body.dispatchGroupsY = frame.plan.plan.dispatchGroupsY;
    body.shaderRsrc1 = request.shader.resource1;
    body.shaderRsrc2 = request.shader.resource2;

    GnmIntegratedInput game = request.game;
    game.overlayCapacityWords = static_cast<std::uint32_t>(views[4].requestedBytes / sizeof(std::uint32_t));
    const GnmIntegratedOverlayInput overlay{body, game, views[4].gpuAddress, static_cast<std::uint32_t*>(views[4].cpuAddress), request.terminalFence};
    const GnmIntegratedOverlayResult packet = buildIntegratedGnmOverlay(overlay);
    if (!packet) {
        slots_.cancelUnsubmitted(ticket);
        return complete(fail(GnmFramePresentError::PacketRejected, FramePlanHandoffError::None, GnmSlotError::None, packet.error));
    }

    const bool pixelCacheHit = request.reusePublishedPixels && publishedPixels_.valid && publishedPixels_.cpuAddress == views[0].cpuAddress && publishedPixels_.gpuAddress == views[0].gpuAddress && publishedPixels_.requestedBytes == views[0].requestedBytes && publishedPixels_.usableBytes == views[0].usableBytes && publishedPixels_.pixelBytes == header.pixelBytes && publishedPixels_.generation == snapshot.generation && publishedPixels_.revision == snapshot.revision;
    if (pixelCacheHit) increment(metrics_.pixelCacheHits);
    else {
        publishedPixels_ = {};
        std::memcpy(views[0].cpuAddress, snapshot.frame->data() + sizeof(header), header.pixelBytes);
        increment(metrics_.pixelUploads);
    }
    std::memcpy(views[1].cpuAddress, request.shader.words, shaderBytes);
    std::memcpy(views[2].cpuAddress, &frame.plan.plan.shaderTable, sizeof(GnmShaderTable));
    std::memset(views[3].cpuAddress, 0, 16u);
    if (!request.writes.publish(request.writes.context, views.data(), views.size())) {
        publishedPixels_ = {};
        slots_.cancelUnsubmitted(ticket);
        return complete(fail(GnmFramePresentError::PublishFailed));
    }
    if (request.reusePublishedPixels) publishedPixels_ = {views[0].cpuAddress, views[0].gpuAddress, views[0].requestedBytes, views[0].usableBytes, header.pixelBytes, snapshot.generation, snapshot.revision, true};
    if (!framePlanGenerationStillActive(mailbox_, frame)) {
        slots_.cancelUnsubmitted(ticket);
        return complete(fail(GnmFramePresentError::StaleFrame));
    }

    const GnmCompletionIdentity identity{ticket, request.surface, packet.packet, frame.plan.plan.frameSequence, request.flipArg};
    Pending& pending = pending_[ticket.slot];
    pending = {ticket, frame, resources, identity, request.terminalFence, false};
    GnmPreparedPresent prepared{packet.packet, frame, ticket, {views[0].gpuAddress, views[1].gpuAddress, views[2].gpuAddress, views[3].gpuAddress, views[4].gpuAddress}, identity, request.terminalFence};
    return complete({prepared, GnmFramePresentError::None, FramePlanHandoffError::None, GnmSlotError::None, GnmIntegratedOverlayError::None, PlanError::None});
}

bool GnmFramePresenter::stillCurrent(const GnmPreparedPresent& prepared) const {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    return lock.owns_lock() && owns(prepared) && !pending_[prepared.ticket.slot].attempted && framePlanGenerationStillActive(mailbox_, prepared.frame);
}

bool GnmFramePresenter::firstUseEligible() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !everAttempted_ && slots_.allRetired();
}

bool GnmFramePresenter::markSubmissionAttempted(const GnmPreparedPresent& prepared) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || !owns(prepared) || pending_[prepared.ticket.slot].attempted || !framePlanGenerationStillActive(mailbox_, prepared.frame)) return false;
    pending_[prepared.ticket.slot].attempted = true;
    everAttempted_ = true;
    return true;
}

bool GnmFramePresenter::cancelUnsubmitted(const GnmPreparedPresent& prepared) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || !owns(prepared) || pending_[prepared.ticket.slot].attempted || !slots_.cancelUnsubmitted(prepared.ticket)) return false;
    pending_[prepared.ticket.slot] = {};
    return true;
}

bool GnmFramePresenter::retire(const GnmPreparedPresent& prepared, std::uint64_t coherentCompletionLabel) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || !owns(prepared) || !pending_[prepared.ticket.slot].attempted || coherentCompletionLabel != prepared.ticket.completionValue()) return false;
    // This label is written before the appended prepareFlip tail. It proves overlay EOP only.
    // None of the five overlay leases may be retired here. The registered scanout surface is game-owned.
    return false;
}

std::optional<GnmPresenterRetirementReceipt> GnmFramePresenter::retireVerifiedTerminal(const GnmPreparedPresent& prepared, const GnmTerminalCompletionProof& proof) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || !owns(prepared)) return std::nullopt;
    Pending& pending = pending_[prepared.ticket.slot];
    // The opaque protocol proof establishes terminal completion; this slot value is bookkeeping only.
    if (!pending.attempted || !pending.terminalFence.address || !pending.terminalFence.token || !proof.matches(pending.completionIdentity) || !proof.matchesTerminalFence(pending.terminalFence.address, pending.terminalFence.token) || !slots_.retire(prepared.ticket, prepared.ticket.completionValue())) return std::nullopt;
    const GnmCompletionIdentity identity = pending.completionIdentity;
    pending = {};
    return GnmPresenterRetirementReceipt{identity};
}

std::optional<GnmPresenterRetirementReceipt> GnmFramePresenter::retireAfterFlip(const GnmPreparedPresent& prepared, const NativeFlipCompletionCandidate& flip, std::uint64_t coherentCompletionLabel) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!owns(prepared)) return std::nullopt;
    Pending& pending = pending_[prepared.ticket.slot];
    if (!pending.attempted || pending.terminalFence.address || pending.terminalFence.token || !sameGnmCompletionIdentity(pending.completionIdentity, flip.identity) || static_cast<std::uint64_t>(flip.flipArg) != prepared.completionIdentity.flipArg || flip.handle != prepared.completionIdentity.surface.handle || flip.registrationGeneration != prepared.completionIdentity.surface.generation || flip.index != static_cast<std::int32_t>(prepared.completionIdentity.surface.index) || !flip.eventSerial || !flip.submittedNs || flip.observedNs < flip.submittedNs || coherentCompletionLabel != prepared.ticket.completionValue() || !slots_.retire(prepared.ticket, coherentCompletionLabel)) return std::nullopt;
    const GnmCompletionIdentity identity = pending.completionIdentity;
    pending = {};
    return GnmPresenterRetirementReceipt{identity};
}

bool GnmFramePresenter::allRetired() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return slots_.allRetired();
}

GnmPresenterMetrics GnmFramePresenter::metrics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    GnmPresenterMetrics result = metrics_;
    const std::uint64_t busy = lockBusySkipped_.load(std::memory_order_relaxed);
    result.attempts = busy > std::numeric_limits<std::uint64_t>::max() - result.attempts ? std::numeric_limits<std::uint64_t>::max() : result.attempts + busy;
    std::uint64_t& busyCount = result.skipped[static_cast<std::size_t>(GnmFramePresentError::Busy)];
    busyCount = busy > std::numeric_limits<std::uint64_t>::max() - busyCount ? std::numeric_limits<std::uint64_t>::max() : busyCount + busy;
    return result;
}

}
