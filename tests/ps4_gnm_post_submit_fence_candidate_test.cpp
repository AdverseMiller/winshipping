#include "platform/ps4/display/ingame/GnmPostSubmitFenceCandidate.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <type_traits>

using namespace Winshipping::Ps4::Ingame;

namespace {

GnmMemoryView view(std::uint64_t address, std::size_t bytes = 0x4000u) { return {nullptr, address, bytes, bytes}; }

GnmPostSubmitFenceInput input() {
    GnmPostSubmitFenceInput result{};
    result.identity.ticket = {0u, 7u, 2u};
    result.identity.surface = {0x400000u, 0x100000u, 1u, 1u, 3u, 3u, 2u, 1920u, 1080u, 1920u, ReferenceVideoOutFormat, 0u, GpuMode::Neo, 0};
    result.identity.packet.count = 2u;
    result.identity.packet.overlayIndex = 1u;
    result.identity.packet.overlayWordCount = 80u;
    result.identity.packet.directAddresses[0] = 0x100000u;
    result.identity.packet.directBytes[0] = 256u;
    result.identity.packet.directAddresses[1] = 0x200000u;
    result.identity.packet.directBytes[1] = 320u;
    result.identity.packet.computeAddresses[0] = 0x180000u;
    result.identity.packet.computeBytes[0] = 64u;
    result.identity.packet.hasComputeArrays = true;
    result.identity.frameSequence = 9u;
    result.identity.flipArg = 42u;
    result.selectedVideoOutLabelAddress = 0x900000u;
    result.overlayLeases = {view(0x600000u), view(0x610000u), view(0x620000u), view(0x630000u), view(0x640000u)};
    result.command = {view(0x700000u), GnmMemoryKind::Direct, GnmDirectMemoryType::Garlic};
    result.fence = {view(0x800000u), GnmMemoryKind::Direct, GnmDirectMemoryType::Onion};
    return result;
}

GnmPostSubmitFenceObservation observation(const GnmPostSubmitFenceCandidate& candidate) {
    GnmPostSubmitFenceObservation result{};
    result.identity = candidate.identity;
    result.commandAddress = candidate.commandAddress;
    result.fenceAddress = candidate.fenceAddress;
    result.token = candidate.token;
    result.beforeSubmission = candidate.preSubmitFenceValue;
    result.afterFirst = candidate.token;
    result.afterSecond = candidate.token;
    result.originalAccepted = true;
    result.fenceSubmitAccepted = true;
    result.exactSubmissionPairVerified = true;
    result.sameQueueFifoVerified = true;
    result.fencePacketUnchangedVerified = true;
    result.commandLifetimeHeld = true;
    result.directOnionCoherenceVerified = true;
    result.exclusiveFenceWriterVerified = true;
    return result;
}

}

int main() {
    static_assert(!std::is_convertible_v<GnmPostSubmitFenceCandidate, GnmTerminalCompletionProof>);
    const GnmPostSubmitFenceInput valid = input();
    const GnmPostSubmitFenceResult built = buildGnmPostSubmitFenceCandidate(valid);
    assert(built);
    const GnmPostSubmitFenceCandidate& candidate = built.candidate;
    assert(candidate.commandAddress == 0x700000u && candidate.commandBytes() == 24u);
    assert(candidate.fenceAddress == 0x800000u && candidate.token == (2ull << 32 | 7u));
    assert((candidate.words == std::array<std::uint32_t, 6>{0xc0044700u, 0x00000528u, 0x800000u, 0x40000000u, 7u, 2u}));

    auto bad = valid;
    bad.identity.ticket.sequence = 0u;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidIdentity);
    bad = valid;
    bad.identity.packet.overlayWordCount = 0x40000040u;
    bad.identity.packet.directBytes[1] = 256u;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidIdentity);
    bad = valid;
    bad.command.directType = GnmDirectMemoryType::Onion;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidAllocation);
    bad = valid;
    bad.fence.kind = GnmMemoryKind::Flexible;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidAllocation);
    bad = valid;
    bad.command.view.gpuAddress += 4u;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidAllocation);
    bad = valid;
    bad.command.view.usableBytes = 20u;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidAllocation);
    bad = valid;
    bad.command.view.requestedBytes = 20u;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidAllocation);
    bad = valid;
    bad.fence.view.requestedBytes = 4u;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidAllocation);
    bad = valid;
    bad.fence.view.gpuAddress = valid.command.view.gpuAddress;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::OverlappingAllocation);
    bad = valid;
    bad.command.view.gpuAddress = valid.identity.surface.address;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::OverlappingAllocation);
    bad = valid;
    bad.command.view.gpuAddress = valid.identity.packet.directAddresses[1];
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::OverlappingAllocation);
    bad = valid;
    bad.fence.view.gpuAddress = valid.identity.packet.computeAddresses[0];
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::OverlappingAllocation);
    bad = valid;
    bad.command.view.gpuAddress = valid.overlayLeases[2].gpuAddress;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::OverlappingAllocation);
    bad = valid;
    bad.fence.view.gpuAddress = valid.overlayLeases[4].gpuAddress;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::OverlappingAllocation);
    bad = valid;
    bad.fence.view.gpuAddress = valid.selectedVideoOutLabelAddress;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::OverlappingAllocation);
    bad = valid;
    bad.selectedVideoOutLabelAddress = 0u;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::InvalidAllocation);
    bad = valid;
    bad.preSubmitFenceValue = candidate.token;
    assert(buildGnmPostSubmitFenceCandidate(bad).error == GnmPostSubmitFenceError::StaleInitialValue);

    auto seen = observation(candidate);
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::FreshWriteCandidate);
    auto changed = candidate;
    changed.words[4] ^= 1u;
    assert(assessGnmPostSubmitFenceCandidate(changed, seen) == GnmPostSubmitFenceVerdict::InvalidCandidate);
    seen.identity.frameSequence++;
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::IdentityMismatch);
    seen = observation(candidate);
    seen.commandAddress += 256u;
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::BindingMismatch);
    seen = observation(candidate);
    seen.originalAccepted = false;
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::SubmitUnconfirmed);
    seen = observation(candidate);
    seen.fenceSubmitAccepted = false;
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::SubmitUnconfirmed);
    seen = observation(candidate);
    const std::array<bool GnmPostSubmitFenceObservation::*, 2> orderingFlags = {&GnmPostSubmitFenceObservation::exactSubmissionPairVerified, &GnmPostSubmitFenceObservation::sameQueueFifoVerified};
    for (const auto flag : orderingFlags) {
        seen = observation(candidate);
        seen.*flag = false;
        assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::OrderingUnverified);
    }
    const std::array<bool GnmPostSubmitFenceObservation::*, 4> sourceFlags = {&GnmPostSubmitFenceObservation::fencePacketUnchangedVerified, &GnmPostSubmitFenceObservation::commandLifetimeHeld, &GnmPostSubmitFenceObservation::directOnionCoherenceVerified, &GnmPostSubmitFenceObservation::exclusiveFenceWriterVerified};
    for (const auto flag : sourceFlags) {
        seen = observation(candidate);
        seen.*flag = false;
        assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::SourceUnverified);
    }
    seen = observation(candidate);
    seen.beforeSubmission = candidate.token;
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::StaleInitialValue);
    seen = observation(candidate);
    seen.afterSecond ^= 1u;
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::UnstableFinalValue);
    seen = observation(candidate);
    seen.afterFirst = seen.afterSecond = 0u;
    assert(assessGnmPostSubmitFenceCandidate(candidate, seen) == GnmPostSubmitFenceVerdict::WriteNotObserved);
}
