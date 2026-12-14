#include "platform/ps4/display/ingame/GnmFlipTailObservation.hpp"
#include "platform/ps4/display/ingame/GnmTerminalFenceTail.hpp"

#include <array>
#include <cassert>
#include <cstdint>

namespace {

using Tail = std::array<std::uint32_t, 64>;
using Winshipping::Ps4::Ingame::GnmTerminalFenceTailError;
using Winshipping::Ps4::Ingame::GnmTailEndPacketKind;
using Winshipping::Ps4::Ingame::makeGnmTerminalFenceTail;
using Winshipping::Ps4::Ingame::observeGnmFlipTailPatch;

constexpr std::uint64_t Fence = 0x112340000ull;
constexpr std::uint32_t Token = 0x8A42D031u;

Tail gameTail(std::uint32_t marker = 0x68750777u) {
    Tail tail{};
    tail[0] = 0xC03E1000u;
    tail[1] = marker;
    for (std::size_t index = 2; index < tail.size(); ++index) tail[index] = 0xA5000000u | static_cast<std::uint32_t>(index);
    if (marker == 0x68750778u) tail[2] &= ~3u;
    return tail;
}

Tail patchedBySavedDriver(const Tail& before) {
    Tail after = before;
    after[0] = 0xC0033700u;
    after[1] = 0x500u;
    after[2] = 0x23450000u;
    after[3] = 0x12u;
    after[4] = 1u;
    after[5] = 0xC0331000u;
    after[6] = 0x68750776u;
    after[58] = 0xC0044700u;
    after[59] = 0x528u;
    after[60] = static_cast<std::uint32_t>(Fence);
    after[61] = 0x22000000u | static_cast<std::uint32_t>(Fence >> 32);
    after[62] = Token;
    after[63] = 0u;
    return after;
}

}

int main() {
    const Tail original = gameTail();
    Tail output{};
    const auto result = makeGnmTerminalFenceTail(original.data(), original.size(), Fence, Token, output.data());
    assert(result && result.fenceAddress == Fence && result.token == Token);
    assert(original == gameTail() && output[0] == original[0] && output[1] == 0x68750781u);
    assert(output[2] == static_cast<std::uint32_t>(Fence) && output[3] == static_cast<std::uint32_t>(Fence >> 32) && output[4] == Token && output[5] == 0x28u && output[6] == 0u);
    for (std::size_t index = 7; index < output.size(); ++index) assert(output[index] == original[index]);
    const Tail patched = patchedBySavedDriver(output);
    const auto observed = observeGnmFlipTailPatch(output.data(), patched.data(), output.size());
    assert(observed && observed.endPacket == GnmTailEndPacketKind::WriteConfirmedEop32 && observed.terminalWriteAddress == Fence && observed.terminalWriteValue == Token);

    Tail unchanged{};
    unchanged.fill(0xDCBA9876u);
    const Tail sentinel = unchanged;
    for (std::uint32_t marker : {0x68750778u, 0x68750780u, 0x68750781u}) {
        Tail other = gameTail(marker);
        assert(makeGnmTerminalFenceTail(other.data(), other.size(), Fence, Token, unchanged.data()).error == GnmTerminalFenceTailError::UnsupportedMarker && unchanged == sentinel);
    }
    Tail unknown = gameTail(0x6875077Au);
    assert(makeGnmTerminalFenceTail(unknown.data(), unknown.size(), Fence, Token, unchanged.data()).error == GnmTerminalFenceTailError::InvalidInput && unchanged == sentinel);
    Tail wrongHeader = gameTail();
    wrongHeader[0] = 0u;
    assert(makeGnmTerminalFenceTail(wrongHeader.data(), wrongHeader.size(), Fence, Token, unchanged.data()).error == GnmTerminalFenceTailError::InvalidInput && unchanged == sentinel);
    assert(makeGnmTerminalFenceTail(original.data(), original.size() - 1u, Fence, Token, unchanged.data()).error == GnmTerminalFenceTailError::InvalidInput && unchanged == sentinel);
    assert(makeGnmTerminalFenceTail(original.data(), original.size(), 0x10004u, Token, unchanged.data()).error == GnmTerminalFenceTailError::InvalidFence && unchanged == sentinel);
    assert(makeGnmTerminalFenceTail(original.data(), original.size(), 1ull << 48, Token, unchanged.data()).error == GnmTerminalFenceTailError::InvalidFence && unchanged == sentinel);
    assert(makeGnmTerminalFenceTail(original.data(), original.size(), Fence, 0u, unchanged.data()).error == GnmTerminalFenceTailError::InvalidFence && unchanged == sentinel);
    Tail aliased = gameTail();
    assert(makeGnmTerminalFenceTail(aliased.data(), aliased.size(), Fence, Token, aliased.data()).error == GnmTerminalFenceTailError::OverlappingBuffers && aliased == original);
    std::array<std::uint32_t, 65> partial{};
    for (std::size_t index = 0; index < original.size(); ++index) partial[index] = original[index];
    assert(makeGnmTerminalFenceTail(partial.data(), original.size(), Fence, Token, partial.data() + 1u).error == GnmTerminalFenceTailError::OverlappingBuffers);
    return 0;
}
