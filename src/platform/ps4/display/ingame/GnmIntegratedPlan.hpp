#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

constexpr std::uint32_t MaximumIntegratedBuffers = 8;
// Matching 14.02 libSceGnmDriverForNeoMode.sprx checks command-byte sizes below 0x003FFFFD.
constexpr std::uint32_t MaximumIntegratedCommandBytes = 0x003FFFFCu;

struct GnmCommandView {
    std::uint64_t address{};
    std::uint32_t byteCount{};
};

struct GnmIntegratedInput {
    const GnmCommandView* direct{};
    const GnmCommandView* compute{};
    std::uint32_t count{};
    const std::uint32_t* finalDirectSuffix{};
    std::uint32_t suffixWords{};
    std::uint32_t surfaceFormat{};
    // A separately validated compositor DCB body; it must not contain a prepareFlip tail.
    std::uint32_t overlayWords{};
    // Size of the caller-owned GPU-visible DCB allocation in dwords.
    std::uint32_t overlayCapacityWords{};
};

enum class GnmPlannedSource { Game, Overlay };

struct GnmPlannedBuffer {
    GnmPlannedSource source{GnmPlannedSource::Game};
    std::uint32_t sourceIndex{};
    std::uint32_t directBytes{};
    std::uint32_t computeBytes{};
};

struct GnmIntegratedPlan {
    std::array<GnmPlannedBuffer, MaximumIntegratedBuffers> buffers{};
    std::uint32_t count{};
    std::uint32_t overlayIndex{};
    std::uint32_t tailStartWord{};
    std::uint32_t tailWords{};
    std::uint32_t overlayTotalWords{};
    bool replacesTailOnly{};
};

enum class GnmIntegratedError {
    None,
    InvalidInput,
    UnsupportedFormat,
    InvalidBufferCount,
    InvalidDirectBuffer,
    InvalidComputeBuffer,
    InvalidSuffix,
    MissingTail,
    TailOnlyComputeBuffer,
    OverlayCapacity,
    Overflow,
};

struct GnmIntegratedResult {
    GnmIntegratedPlan plan{};
    GnmIntegratedError error{GnmIntegratedError::InvalidInput};
    explicit operator bool() const { return error == GnmIntegratedError::None; }
};

// Plans immutable argument-array metadata from an independently validated, copied DCB suffix.
// The terminal-tail rewrite follows VCFG classic/source/main.c (MIT): https://github.com/Melnikoff07/vcfg/blob/main/classic/source/main.c
// It does not clone command bytes, append the tail, submit work, or authorize a live hook.
GnmIntegratedResult planIntegratedGnmSubmit(const GnmIntegratedInput& input);

}
