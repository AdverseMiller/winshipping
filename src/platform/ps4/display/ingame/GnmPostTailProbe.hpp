#pragma once

#include "platform/ps4/display/ingame/GnmFlipTailObservation.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

enum class GnmPostTailProbeVerdict {
    RejectedTail,
    NoConfirmedTerminalWrite,
    InvalidExpectedLabel,
    VideoOutLabelAlias,
    TerminalAddressMismatch,
    TerminalValueMismatch,
    StaleInitialValue,
    UnstableFinalValue,
    WriteNotObserved,
    FreshWriteCandidate,
};

struct GnmPostTailLabelSamples {
    std::uint64_t expectedGpuAddress{};
    std::uint32_t expectedValue{};
    std::uint32_t beforeSubmission{};
    std::uint32_t afterSubmissionFirst{};
    std::uint32_t afterSubmissionSecond{};
};

// Classifies read-only observations of a driver-patched terminal tail and one
// caller-owned label. FreshWriteCandidate is diagnostic, not a retirement
// authorization: the caller must separately establish mapping coherence and
// submission attribution. VideoOut surface release is a separate boundary.
GnmPostTailProbeVerdict assessGnmPostTailLabel(const GnmFlipTailPatchObservation& tail, const GnmPostTailLabelSamples& samples);

}
