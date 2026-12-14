#pragma once

#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"
#include "platform/ps4/display/ingame/GnmMemory.hpp"

#include <array>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct GnmPostSubmitFenceAllocation {
    GnmMemoryView view{};
    GnmMemoryKind kind{GnmMemoryKind::Flexible};
    GnmDirectMemoryType directType{GnmDirectMemoryType::Onion};
};

struct GnmPostSubmitFenceInput {
    GnmCompletionIdentity identity{};
    std::uint64_t selectedVideoOutLabelAddress{};
    std::array<GnmMemoryView, 5> overlayLeases{};
    GnmPostSubmitFenceAllocation command{};
    GnmPostSubmitFenceAllocation fence{};
    std::uint64_t preSubmitFenceValue{};
};

enum class GnmPostSubmitFenceError { None, InvalidIdentity, InvalidAllocation, OverlappingAllocation, StaleInitialValue };

struct GnmPostSubmitFenceCandidate {
    GnmCompletionIdentity identity{};
    std::uint64_t commandAddress{};
    std::uint64_t fenceAddress{};
    std::uint64_t token{};
    std::uint64_t preSubmitFenceValue{};
    std::array<std::uint32_t, 6> words{};
    std::uint32_t commandBytes() const { return static_cast<std::uint32_t>(words.size() * sizeof(words[0])); }
};

struct GnmPostSubmitFenceResult {
    GnmPostSubmitFenceCandidate candidate{};
    GnmPostSubmitFenceError error{GnmPostSubmitFenceError::InvalidIdentity};
    explicit operator bool() const { return error == GnmPostSubmitFenceError::None; }
};

// Builds a separate EOP-only DCB candidate for an ordered submit after the
// original submit-and-flip returns. This function never submits or retires GPU
// resources. Allocation types and ownership must be verified by a native
// adapter; these caller-supplied descriptions alone are not proof.
GnmPostSubmitFenceResult buildGnmPostSubmitFenceCandidate(const GnmPostSubmitFenceInput& input);

struct GnmPostSubmitFenceObservation {
    GnmCompletionIdentity identity{};
    std::uint64_t commandAddress{};
    std::uint64_t fenceAddress{};
    std::uint64_t token{};
    std::uint64_t beforeSubmission{};
    std::uint64_t afterFirst{};
    std::uint64_t afterSecond{};
    bool originalAccepted{};
    bool fenceSubmitAccepted{};
    bool exactSubmissionPairVerified{};
    bool sameQueueFifoVerified{};
    bool fencePacketUnchangedVerified{};
    bool commandLifetimeHeld{};
    bool directOnionCoherenceVerified{};
    bool exclusiveFenceWriterVerified{};
};

enum class GnmPostSubmitFenceVerdict { InvalidCandidate, IdentityMismatch, BindingMismatch, SubmitUnconfirmed, OrderingUnverified, SourceUnverified, StaleInitialValue, UnstableFinalValue, WriteNotObserved, FreshWriteCandidate };

// Even FreshWriteCandidate is diagnostic only. It cannot mint a terminal proof
// or release the five leases until native queue ordering and memory coherence
// have been independently established on the target build.
GnmPostSubmitFenceVerdict assessGnmPostSubmitFenceCandidate(const GnmPostSubmitFenceCandidate& candidate, const GnmPostSubmitFenceObservation& observation);

}
