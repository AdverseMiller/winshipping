#pragma once

#include "platform/ps4/display/ingame/CompositorPlan.hpp"
#include "platform/ps4/display/ingame/GnmIntegratedPacket.hpp"
#include "platform/ps4/display/ingame/GnmSlotRetirement.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Winshipping::Ps4::Ingame {

struct GnmCompletionIdentity {
    GnmSlotTicket ticket{};
    RegisteredSurface surface{};
    GnmIntegratedPacket packet{};
    std::uint64_t frameSequence{};
    std::uint64_t flipArg{};
};

inline bool sameGnmCompletionIdentity(const GnmCompletionIdentity& first, const GnmCompletionIdentity& second) {
    const GnmSlotTicket& a = first.ticket;
    const GnmSlotTicket& b = second.ticket;
    const RegisteredSurface& x = first.surface;
    const RegisteredSurface& y = second.surface;
    const GnmIntegratedPacket& p = first.packet;
    const GnmIntegratedPacket& q = second.packet;
    return a.slot == b.slot && a.sequence == b.sequence && a.generation == b.generation && x.address == y.address && x.allocationBytes == y.allocationBytes && x.handle == y.handle && x.index == y.index && x.generation == y.generation && x.registeredMask == y.registeredMask && x.bufferCount == y.bufferCount && x.width == y.width && x.height == y.height && x.pixelPitch == y.pixelPitch && x.pixelFormat == y.pixelFormat && x.tilingMode == y.tilingMode && x.gpuMode == y.gpuMode && x.registrationGroup == y.registrationGroup && p.directAddresses == q.directAddresses && p.directBytes == q.directBytes && p.computeAddresses == q.computeAddresses && p.computeBytes == q.computeBytes && p.count == q.count && p.overlayIndex == q.overlayIndex && p.overlayWordCount == q.overlayWordCount && p.hasComputeArrays == q.hasComputeArrays && first.frameSequence == second.frameSequence && first.flipArg == second.flipArg;
}

struct GnmCompletionBinding {
    GnmCompletionIdentity identity{};
    std::uint64_t terminalFenceAddress{};
    std::uint32_t terminalToken{};
    std::uint32_t preSubmitFenceValue{};
};

class GnmTerminalCompletionProof {
public:
    GnmTerminalCompletionProof(const GnmTerminalCompletionProof&) = default;
    GnmTerminalCompletionProof(GnmTerminalCompletionProof&&) = default;
    GnmTerminalCompletionProof& operator=(const GnmTerminalCompletionProof&) = delete;
    GnmTerminalCompletionProof& operator=(GnmTerminalCompletionProof&&) = delete;
    const GnmCompletionIdentity& identity() const noexcept { return binding_.identity; }
    bool matches(const GnmCompletionIdentity& identity) const { return sameGnmCompletionIdentity(binding_.identity, identity); }
    bool matches(const GnmCompletionBinding& binding) const { return matches(binding.identity) && binding_.terminalFenceAddress == binding.terminalFenceAddress && binding_.terminalToken == binding.terminalToken && binding_.preSubmitFenceValue == binding.preSubmitFenceValue; }
    bool matchesTerminalFence(std::uint64_t address, std::uint32_t token) const { return binding_.terminalFenceAddress == address && binding_.terminalToken == token; }

private:
    friend class GnmCompletionProtocol;
    explicit GnmTerminalCompletionProof(const GnmCompletionBinding& binding) : binding_(binding) {}
    const GnmCompletionBinding binding_;
};

struct GnmTerminalCompletionObservation {
    GnmCompletionIdentity identity{};
    const std::uint32_t* tailBeforeDriver{};
    const std::uint32_t* tailAfterDriver{};
    std::size_t tailWords{};
    std::uint32_t fenceAfterFirst{};
    std::uint32_t fenceAfterSecond{};
    bool stableTailCopiesVerified{};
    bool directOnionCoherenceVerified{};
    bool mappingHeldThroughSubmit{};
    bool exclusiveFenceWriterVerified{};
};

struct GnmVideoOutReleaseObservation {
    GnmCompletionIdentity identity{};
    std::uint64_t nativeReleaseEvent{};
    bool nativeReleaseOrderingVerified{};
    bool surfaceNoLongerScanned{};
};

enum class GnmCompletionError { None, InvalidBinding, WrongStage, IdentityMismatch, SubmitFailed, SourceUnverified, TerminalMismatch, ScanoutUnverified };

// One submission only. The caller must supply independently verified native
// observations. No current console adapter can establish fence coherence or
// VideoOut release ordering, so this model is not an active retirement path.
// Binding validates the known command and scanout ranges; the caller must
// also prove a dedicated Direct Onion fence disjoint from the other overlay
// leases and a token unique among pending submissions.
class GnmCompletionProtocol {
public:
    bool arm(GnmCompletionBinding binding);
    GnmCompletionError markSubmissionAttempted(const GnmCompletionIdentity& identity);
    GnmCompletionError markOriginalReturned(const GnmCompletionIdentity& identity, bool originalAccepted);
    GnmCompletionError observeTerminal(const GnmTerminalCompletionObservation& observation);
    GnmCompletionError observeVideoOutRelease(const GnmVideoOutReleaseObservation& observation);
    // Terminal GPU completion can release the five overlay-owned leases only.
    bool overlayLeasesComplete(const GnmCompletionIdentity& identity) const;
    std::optional<GnmTerminalCompletionProof> overlayLeaseProof(const GnmCompletionIdentity& identity) const;
    // A separate native release event concerns the game's scanout surface.
    // It does not grant ownership of that game allocation to the overlay.
    bool scanoutReleaseObserved(const GnmCompletionIdentity& identity) const;

private:
    enum class State { Empty, Armed, Attempted, Returned, TerminalConfirmed, ScanoutConfirmed, Failed };
    bool matches(const GnmCompletionIdentity& identity) const;

    GnmCompletionBinding binding_{};
    State state_{State::Empty};
};

}
