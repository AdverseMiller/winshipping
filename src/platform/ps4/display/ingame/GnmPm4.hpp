#pragma once

#include "platform/ps4/display/ingame/GnmSlotRetirement.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

enum class GnmSubmissionPath {
    Unknown,
    DecoupledVideoOutFlip,
    IntegratedSubmitAndFlip,
};

struct GnmPm4Input {
    GnmSubmissionPath submissionPath{GnmSubmissionPath::Unknown};
    std::uint64_t destinationAddress{};
    std::uint64_t destinationBytes{};
    std::uint64_t shaderAddress{};
    std::uint64_t shaderBytes{};
    std::uint64_t tableAddress{};
    std::uint64_t tableBytes{};
    std::uint64_t fenceAddress{};
    std::uint64_t fenceBytes{};
    GnmSlotTicket ticket{};
    std::uint32_t dispatchGroupsX{};
    std::uint32_t dispatchGroupsY{};
    std::uint32_t shaderRsrc1{};
    std::uint32_t shaderRsrc2{};
};

struct GnmPm4Stream {
    std::uint32_t words[96]{};
    std::uint32_t wordCount{};
};

enum class Pm4Error {
    None,
    UnsupportedSubmissionPath,
    InvalidAddress,
    InvalidSpan,
    OverlappingRanges,
    InvalidTicket,
    InvalidDispatch,
    InvalidShaderResources,
    Overflow,
};

struct Pm4Result {
    GnmPm4Stream stream{};
    Pm4Error error{Pm4Error::InvalidAddress};
    explicit operator bool() const { return error == Pm4Error::None; }
};

// CPU-side packet generation only; no GPU allocation, upload, label initialization, submission, or completion wait.
Pm4Result buildGnmPm4(const GnmPm4Input& input);
// Returns the same post-pass body for an integrated submit. The caller must move the game's
// validated prepareFlip tail behind this body before submitting the replacement DCB.
Pm4Result buildIntegratedGnmPm4Body(const GnmPm4Input& input);

}
