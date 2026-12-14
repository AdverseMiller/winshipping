#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

enum class GnmFlipTailError { None, InvalidInput, Missing };

struct GnmFlipTail {
    std::size_t startWord{};
    std::size_t wordCount{};
    bool tailOnly{};
};

struct GnmFlipTailResult {
    GnmFlipTail tail{};
    GnmFlipTailError error{GnmFlipTailError::InvalidInput};
    explicit operator bool() const { return error == GnmFlipTailError::None; }
};

// Match the final 64-dword prepareFlip NOP accepted by the saved target build 43.11 GNM library.
// The caller must provide a protected copy of the DCB suffix; this is not a live flip-path proof.
GnmFlipTailResult locateGnmFlipTail(const std::uint32_t* words, std::size_t wordCount);

struct GnmExistingTerminalCandidate {
    std::size_t tailStartWord{};
    std::uint64_t address{};
    std::uint32_t token{};
    std::uint32_t event{};
};

enum class GnmExistingTerminalError { None, InvalidInput, UnsupportedMarker, InvalidAddress, InvalidToken, UnsupportedEvent };

struct GnmExistingTerminalResult {
    GnmExistingTerminalCandidate candidate{};
    GnmExistingTerminalError error{GnmExistingTerminalError::InvalidInput};
    explicit operator bool() const { return error == GnmExistingTerminalError::None; }
};

// Inspect the final copied 0x81 game tail without rewriting it. The saved
// driver masks the low two address bits and high sixteen bits of word 3 when
// forming its 32-bit EOP write destination. This is only a CPU-side candidate:
// mapping, GPU visibility, exclusive writer, and frame attribution are unknown.
GnmExistingTerminalResult inspectExistingGnmTerminalTail(const std::uint32_t* words, std::size_t wordCount);

}
