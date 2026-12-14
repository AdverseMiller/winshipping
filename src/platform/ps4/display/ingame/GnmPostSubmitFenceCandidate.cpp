#include "platform/ps4/display/ingame/GnmPostSubmitFenceCandidate.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t GpuAddressLimit = 1ull << 48;

bool validRange(std::uint64_t address, std::uint64_t bytes, std::uint64_t alignment) { return address >= 0x10000u && address < GpuAddressLimit && bytes && bytes <= GpuAddressLimit - address && !(address & (alignment - 1u)); }

bool validView(const GnmMemoryView& view, std::uint64_t alignment, std::uint64_t minimumBytes) { return view.requestedBytes >= minimumBytes && view.requestedBytes <= view.usableBytes && validRange(view.gpuAddress, view.usableBytes, alignment); }

bool overlaps(std::uint64_t first, std::uint64_t firstBytes, std::uint64_t second, std::uint64_t secondBytes) { return first < second + secondBytes && second < first + firstBytes; }

bool validIdentity(const GnmCompletionIdentity& identity) {
    const GnmSlotTicket& ticket = identity.ticket;
    const RegisteredSurface& surface = identity.surface;
    const GnmIntegratedPacket& packet = identity.packet;
    if (ticket.slot >= 8u || !ticket.sequence || !ticket.generation || !identity.frameSequence) return false;
    if (!validRange(surface.address, surface.allocationBytes, 1u) || !surface.generation || surface.registrationGroup < 0 || !surface.bufferCount || surface.bufferCount > 8u || surface.index >= surface.bufferCount || !(surface.registeredMask & (1u << surface.index))) return false;
    if (!packet.count || packet.count > MaximumIntegratedBuffers || packet.overlayIndex >= packet.count || packet.overlayWordCount < 64u || packet.overlayWordCount > MaximumIntegratedCommandBytes / sizeof(std::uint32_t)) return false;
    if (packet.directBytes[packet.overlayIndex] != packet.overlayWordCount * sizeof(std::uint32_t)) return false;
    for (std::uint32_t index = 0; index < packet.count; ++index) {
        if (!validRange(packet.directAddresses[index], packet.directBytes[index], 4u)) return false;
        if (packet.computeBytes[index] && !validRange(packet.computeAddresses[index], packet.computeBytes[index], 4u)) return false;
    }
    return true;
}

bool overlapsIdentity(const GnmCompletionIdentity& identity, std::uint64_t address, std::uint64_t bytes) {
    const RegisteredSurface& surface = identity.surface;
    const GnmIntegratedPacket& packet = identity.packet;
    if (overlaps(surface.address, surface.allocationBytes, address, bytes)) return true;
    for (std::uint32_t index = 0; index < packet.count; ++index) {
        if (overlaps(packet.directAddresses[index], packet.directBytes[index], address, bytes)) return true;
        if (packet.computeBytes[index] && overlaps(packet.computeAddresses[index], packet.computeBytes[index], address, bytes)) return true;
    }
    return false;
}

}

GnmPostSubmitFenceResult buildGnmPostSubmitFenceCandidate(const GnmPostSubmitFenceInput& input) {
    if (!validIdentity(input.identity)) return {{}, GnmPostSubmitFenceError::InvalidIdentity};
    const GnmMemoryView& command = input.command.view;
    const GnmMemoryView& fence = input.fence.view;
    if (input.command.kind != GnmMemoryKind::Direct || input.command.directType != GnmDirectMemoryType::Garlic || input.fence.kind != GnmMemoryKind::Direct || input.fence.directType != GnmDirectMemoryType::Onion || !validRange(input.selectedVideoOutLabelAddress, 16u * sizeof(std::uint64_t), 8u) || input.selectedVideoOutLabelAddress < 0x10000u + 15u * sizeof(std::uint64_t) || !validView(command, 256u, 6u * sizeof(std::uint32_t)) || !validView(fence, 8u, sizeof(std::uint64_t))) return {{}, GnmPostSubmitFenceError::InvalidAllocation};
    for (const GnmMemoryView& lease : input.overlayLeases) {
        if (!validView(lease, 1u, 1u)) return {{}, GnmPostSubmitFenceError::InvalidAllocation};
        if (overlaps(lease.gpuAddress, lease.usableBytes, command.gpuAddress, command.usableBytes) || overlaps(lease.gpuAddress, lease.usableBytes, fence.gpuAddress, fence.usableBytes)) return {{}, GnmPostSubmitFenceError::OverlappingAllocation};
    }
    const std::uint64_t possibleVideoOutLabelStart = input.selectedVideoOutLabelAddress - 15u * sizeof(std::uint64_t);
    const std::uint64_t possibleVideoOutLabelBytes = 31u * sizeof(std::uint64_t);
    if (overlaps(command.gpuAddress, command.usableBytes, fence.gpuAddress, fence.usableBytes) || overlapsIdentity(input.identity, command.gpuAddress, command.usableBytes) || overlapsIdentity(input.identity, fence.gpuAddress, fence.usableBytes) || overlaps(command.gpuAddress, command.usableBytes, possibleVideoOutLabelStart, possibleVideoOutLabelBytes) || overlaps(fence.gpuAddress, fence.usableBytes, possibleVideoOutLabelStart, possibleVideoOutLabelBytes)) return {{}, GnmPostSubmitFenceError::OverlappingAllocation};
    const std::uint64_t token = input.identity.ticket.completionValue();
    if (input.preSubmitFenceValue == token) return {{}, GnmPostSubmitFenceError::StaleInitialValue};
    GnmPostSubmitFenceCandidate candidate{};
    candidate.identity = input.identity;
    candidate.commandAddress = command.gpuAddress;
    candidate.fenceAddress = fence.gpuAddress;
    candidate.token = token;
    candidate.preSubmitFenceValue = input.preSubmitFenceValue;
    candidate.words = {0xc0044700u, 0x00000528u, static_cast<std::uint32_t>(fence.gpuAddress), 0x40000000u | static_cast<std::uint32_t>(fence.gpuAddress >> 32), static_cast<std::uint32_t>(token), static_cast<std::uint32_t>(token >> 32)};
    return {candidate, GnmPostSubmitFenceError::None};
}

GnmPostSubmitFenceVerdict assessGnmPostSubmitFenceCandidate(const GnmPostSubmitFenceCandidate& candidate, const GnmPostSubmitFenceObservation& observation) {
    const std::array<std::uint32_t, 6> expected = {0xc0044700u, 0x00000528u, static_cast<std::uint32_t>(candidate.fenceAddress), 0x40000000u | static_cast<std::uint32_t>(candidate.fenceAddress >> 32), static_cast<std::uint32_t>(candidate.token), static_cast<std::uint32_t>(candidate.token >> 32)};
    if (!validIdentity(candidate.identity) || !validRange(candidate.commandAddress, candidate.commandBytes(), 256u) || !validRange(candidate.fenceAddress, sizeof(std::uint64_t), 8u) || candidate.token != candidate.identity.ticket.completionValue() || candidate.preSubmitFenceValue == candidate.token || candidate.words != expected) return GnmPostSubmitFenceVerdict::InvalidCandidate;
    if (!sameGnmCompletionIdentity(candidate.identity, observation.identity)) return GnmPostSubmitFenceVerdict::IdentityMismatch;
    if (candidate.commandAddress != observation.commandAddress || candidate.fenceAddress != observation.fenceAddress || candidate.token != observation.token) return GnmPostSubmitFenceVerdict::BindingMismatch;
    if (!observation.originalAccepted || !observation.fenceSubmitAccepted) return GnmPostSubmitFenceVerdict::SubmitUnconfirmed;
    if (!observation.exactSubmissionPairVerified || !observation.sameQueueFifoVerified) return GnmPostSubmitFenceVerdict::OrderingUnverified;
    if (!observation.fencePacketUnchangedVerified || !observation.commandLifetimeHeld || !observation.directOnionCoherenceVerified || !observation.exclusiveFenceWriterVerified) return GnmPostSubmitFenceVerdict::SourceUnverified;
    if (candidate.preSubmitFenceValue != observation.beforeSubmission || observation.beforeSubmission == candidate.token) return GnmPostSubmitFenceVerdict::StaleInitialValue;
    if (observation.afterFirst != observation.afterSecond) return GnmPostSubmitFenceVerdict::UnstableFinalValue;
    if (observation.afterFirst != candidate.token) return GnmPostSubmitFenceVerdict::WriteNotObserved;
    return GnmPostSubmitFenceVerdict::FreshWriteCandidate;
}

}
