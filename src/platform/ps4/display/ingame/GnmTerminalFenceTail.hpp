#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

enum class GnmTerminalFenceTailError { None, InvalidInput, UnsupportedMarker, InvalidFence, OverlappingBuffers };

struct GnmTerminalFenceTailResult {
    GnmTerminalFenceTailError error{GnmTerminalFenceTailError::InvalidInput};
    std::uint64_t fenceAddress{};
    std::uint32_t token{};
    explicit operator bool() const { return error == GnmTerminalFenceTailError::None; }
};

// Prepare only an overlay-owned copy of the saved GNM driver's 64-word flip tail.
// The caller must own a dedicated, coherent Direct Onion fence outside all VideoOut
// label and command-buffer ranges. This is an offline terminal-EOP candidate, not
// authorization to submit, poll, or retire resources on the console.
GnmTerminalFenceTailResult makeGnmTerminalFenceTail(const std::uint32_t* original, std::size_t wordCount, std::uint64_t fenceAddress, std::uint32_t token, std::uint32_t* output);

}
