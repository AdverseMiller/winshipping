#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

enum class GnmTailEndPacketKind { None, AsyncWriteData32, InterruptOnlyEop, WriteConfirmedEop32 };
enum class GnmFlipTailPatchError { None, InvalidInput, MissingPrepareFlip, UnexpectedDriverPatch };

struct GnmFlipTailPatchObservation {
    GnmFlipTailPatchError error{GnmFlipTailPatchError::InvalidInput};
    GnmTailEndPacketKind endPacket{GnmTailEndPacketKind::None};
    std::uint32_t marker{};
    std::uint64_t bufferLabelAddress{};
    std::uint64_t terminalWriteAddress{};
    std::uint32_t terminalWriteValue{};
    explicit operator bool() const { return error == GnmFlipTailPatchError::None; }
};

// Decode two stable CPU copies of the same final 64-dword direct-buffer tail.
// This matches the saved Neo GNM driver's patch shape only. A matching result
// proves neither GPU execution, CPU/GPU coherence, nor VideoOut scanout retirement.
GnmFlipTailPatchObservation observeGnmFlipTailPatch(const std::uint32_t* before, const std::uint32_t* after, std::size_t wordCount);

}
