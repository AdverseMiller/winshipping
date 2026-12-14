#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"

#include "platform/ps4/display/ingame/GnmFlipTailObservation.hpp"
#include "platform/ps4/display/ingame/GnmPostTailProbe.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;

bool overlap(std::uint64_t address, std::uint64_t bytes, std::uint64_t point, std::uint64_t pointBytes) {
    if (address <= point) return point - address < bytes;
    return address - point < pointBytes;
}

bool validBinding(const GnmCompletionBinding& binding) {
    const GnmCompletionIdentity& identity = binding.identity;
    const RegisteredSurface& surface = identity.surface;
    const GnmIntegratedPacket& packet = identity.packet;
    if (identity.ticket.slot >= 8u || !identity.ticket.sequence || !identity.ticket.generation || !identity.frameSequence) return false;
    if (surface.address < 0x10000u || surface.address >= MaximumGpuAddress || !surface.allocationBytes || surface.allocationBytes > MaximumGpuAddress - surface.address || !surface.generation || surface.registrationGroup < 0 || !surface.bufferCount || surface.bufferCount > 8u || surface.index >= surface.bufferCount || !(surface.registeredMask & (1u << surface.index))) return false;
    if (!packet.count || packet.count > MaximumIntegratedBuffers || packet.overlayIndex >= packet.count || packet.overlayWordCount < 64u || packet.overlayWordCount > MaximumIntegratedCommandBytes / sizeof(std::uint32_t)) return false;
    if (packet.directAddresses[packet.overlayIndex] < 0x10000u || packet.directAddresses[packet.overlayIndex] >= MaximumGpuAddress || packet.directBytes[packet.overlayIndex] != packet.overlayWordCount * sizeof(std::uint32_t) || packet.directBytes[packet.overlayIndex] > MaximumGpuAddress - packet.directAddresses[packet.overlayIndex]) return false;
    if (binding.terminalFenceAddress < 0x10000u || binding.terminalFenceAddress >= MaximumGpuAddress || (binding.terminalFenceAddress & 7u) || binding.terminalFenceAddress > MaximumGpuAddress - sizeof(std::uint32_t) || !binding.terminalToken || binding.preSubmitFenceValue == binding.terminalToken) return false;
    if (overlap(surface.address, surface.allocationBytes, binding.terminalFenceAddress, sizeof(std::uint32_t))) return false;
    for (std::uint32_t index = 0; index < packet.count; ++index) {
        if (packet.directAddresses[index] < 0x10000u || packet.directAddresses[index] >= MaximumGpuAddress || !packet.directBytes[index] || packet.directBytes[index] > MaximumGpuAddress - packet.directAddresses[index] || overlap(packet.directAddresses[index], packet.directBytes[index], binding.terminalFenceAddress, sizeof(std::uint32_t))) return false;
        if (packet.computeBytes[index] && (packet.computeAddresses[index] < 0x10000u || packet.computeAddresses[index] >= MaximumGpuAddress || packet.computeBytes[index] > MaximumGpuAddress - packet.computeAddresses[index] || overlap(packet.computeAddresses[index], packet.computeBytes[index], binding.terminalFenceAddress, sizeof(std::uint32_t)))) return false;
    }
    return true;
}

}

bool GnmCompletionProtocol::arm(GnmCompletionBinding binding) {
    if (state_ != State::Empty || !validBinding(binding)) return false;
    binding_ = binding;
    state_ = State::Armed;
    return true;
}

bool GnmCompletionProtocol::matches(const GnmCompletionIdentity& identity) const { return state_ != State::Empty && sameGnmCompletionIdentity(binding_.identity, identity); }

GnmCompletionError GnmCompletionProtocol::markSubmissionAttempted(const GnmCompletionIdentity& identity) {
    if (state_ != State::Armed) return GnmCompletionError::WrongStage;
    if (!matches(identity)) return GnmCompletionError::IdentityMismatch;
    state_ = State::Attempted;
    return GnmCompletionError::None;
}

GnmCompletionError GnmCompletionProtocol::markOriginalReturned(const GnmCompletionIdentity& identity, bool originalAccepted) {
    if (state_ != State::Attempted) return GnmCompletionError::WrongStage;
    if (!matches(identity)) return GnmCompletionError::IdentityMismatch;
    if (!originalAccepted) {
        state_ = State::Failed;
        return GnmCompletionError::SubmitFailed;
    }
    state_ = State::Returned;
    return GnmCompletionError::None;
}

GnmCompletionError GnmCompletionProtocol::observeTerminal(const GnmTerminalCompletionObservation& observation) {
    if (state_ != State::Returned) return GnmCompletionError::WrongStage;
    if (!matches(observation.identity)) return GnmCompletionError::IdentityMismatch;
    if (!observation.stableTailCopiesVerified || !observation.directOnionCoherenceVerified || !observation.mappingHeldThroughSubmit || !observation.exclusiveFenceWriterVerified) return GnmCompletionError::SourceUnverified;
    const GnmFlipTailPatchObservation tail = observeGnmFlipTailPatch(observation.tailBeforeDriver, observation.tailAfterDriver, observation.tailWords);
    const GnmPostTailLabelSamples samples{binding_.terminalFenceAddress, binding_.terminalToken, binding_.preSubmitFenceValue, observation.fenceAfterFirst, observation.fenceAfterSecond};
    if (assessGnmPostTailLabel(tail, samples) != GnmPostTailProbeVerdict::FreshWriteCandidate) return GnmCompletionError::TerminalMismatch;
    state_ = State::TerminalConfirmed;
    return GnmCompletionError::None;
}

GnmCompletionError GnmCompletionProtocol::observeVideoOutRelease(const GnmVideoOutReleaseObservation& observation) {
    if (state_ != State::TerminalConfirmed) return GnmCompletionError::WrongStage;
    if (!matches(observation.identity)) return GnmCompletionError::IdentityMismatch;
    if (!observation.nativeReleaseEvent || !observation.nativeReleaseOrderingVerified || !observation.surfaceNoLongerScanned) return GnmCompletionError::ScanoutUnverified;
    state_ = State::ScanoutConfirmed;
    return GnmCompletionError::None;
}

bool GnmCompletionProtocol::overlayLeasesComplete(const GnmCompletionIdentity& identity) const { return matches(identity) && (state_ == State::TerminalConfirmed || state_ == State::ScanoutConfirmed); }
std::optional<GnmTerminalCompletionProof> GnmCompletionProtocol::overlayLeaseProof(const GnmCompletionIdentity& identity) const {
    if (!overlayLeasesComplete(identity)) return std::nullopt;
    return GnmTerminalCompletionProof{binding_};
}
bool GnmCompletionProtocol::scanoutReleaseObserved(const GnmCompletionIdentity& identity) const { return matches(identity) && state_ == State::ScanoutConfirmed; }

}
