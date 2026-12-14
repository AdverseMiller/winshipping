#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

using Winshipping::Ps4::Ingame::GnmFlipTailError;
using Winshipping::Ps4::Ingame::GnmExistingTerminalError;
using Winshipping::Ps4::Ingame::inspectExistingGnmTerminalTail;
using Winshipping::Ps4::Ingame::locateGnmFlipTail;

namespace {

void placeTail(std::vector<std::uint32_t>& words, std::size_t start, std::size_t length) {
    words[start] = 0xC0001000u | (static_cast<std::uint32_t>(length - 2u) << 16);
    words[start + 1] = 0x68750777u;
}

}

int main() {
    std::vector<std::uint32_t> exact(96);
    placeTail(exact, 32, 64);
    const auto exactResult = locateGnmFlipTail(exact.data(), exact.size());
    assert(exactResult && exactResult.tail.startWord == 32 && exactResult.tail.wordCount == 64 && !exactResult.tail.tailOnly);

    std::vector<std::uint32_t> tailOnly(64);
    placeTail(tailOnly, 0, 64);
    const auto onlyResult = locateGnmFlipTail(tailOnly.data(), tailOnly.size());
    assert(onlyResult && onlyResult.tail.tailOnly && onlyResult.tail.wordCount == 64);

    std::vector<std::uint32_t> shortTail(48);
    placeTail(shortTail, 28, 20);
    const auto shortResult = locateGnmFlipTail(shortTail.data(), shortTail.size());
    assert(shortResult.error == GnmFlipTailError::InvalidInput);

    std::vector<std::uint32_t> longDcb(4096);
    placeTail(longDcb, 4032, 64);
    const auto longResult = locateGnmFlipTail(longDcb.data(), longDcb.size());
    assert(longResult && longResult.tail.startWord == 4032);

    std::vector<std::uint32_t> preceding(128);
    placeTail(preceding, 0, 64);
    placeTail(preceding, 64, 64);
    assert(locateGnmFlipTail(preceding.data(), preceding.size()).tail.startWord == 64u);

    for (std::uint32_t marker : {0x68750777u, 0x68750778u, 0x68750780u, 0x68750781u}) {
        exact[33] = marker;
        assert(locateGnmFlipTail(exact.data(), exact.size()));
    }
    exact[33] = 0x68750778u;
    exact[34] = 3u;
    assert(locateGnmFlipTail(exact.data(), exact.size()).error == GnmFlipTailError::Missing);
    exact[34] = 0u;
    assert(locateGnmFlipTail(exact.data(), exact.size()));

    exact[33] = 0;
    assert(locateGnmFlipTail(exact.data(), exact.size()).error == GnmFlipTailError::Missing);
    exact[33] = 0x68750777u;
    exact[32] = 0xC03D1000u;
    assert(locateGnmFlipTail(exact.data(), exact.size()).error == GnmFlipTailError::Missing);

    std::array<std::uint32_t, 15> tooShort{};
    assert(locateGnmFlipTail(nullptr, 64).error == GnmFlipTailError::InvalidInput);
    assert(locateGnmFlipTail(tooShort.data(), tooShort.size()).error == GnmFlipTailError::InvalidInput);

    std::vector<std::uint32_t> existing(96);
    placeTail(existing, 32, 64);
    existing[33] = 0x68750781u;
    existing[34] = 0x500003u;
    existing[35] = 0u;
    existing[36] = 0x9AC34211u;
    existing[37] = 0x28u;
    existing[38] = 0u;
    const auto savedExisting = existing;
    const auto candidate = inspectExistingGnmTerminalTail(existing.data(), existing.size());
    assert(candidate && candidate.candidate.tailStartWord == 32u && candidate.candidate.address == 0x500000u && candidate.candidate.token == 0x9AC34211u && candidate.candidate.event == 0x28u);
    assert(existing == savedExisting);
    assert(inspectExistingGnmTerminalTail(existing.data() + 32u, 64u).candidate.tailStartWord == 0u);
    existing[35] = 0xABCD0012u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).candidate.address == 0x1200500000u);
    existing[35] = savedExisting[35];
    existing[33] = 0x68750777u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::UnsupportedMarker);
    existing[33] = 0x68750781u;
    existing[36] = 0u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::InvalidToken);
    existing[36] = savedExisting[36];
    existing[37] = 0x14u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::UnsupportedEvent);
    existing[38] = 0x38u;
    const auto observedTarget = inspectExistingGnmTerminalTail(existing.data(), existing.size());
    assert(observedTarget && observedTarget.candidate.address == 0x500000u && observedTarget.candidate.token == 0x9AC34211u && observedTarget.candidate.event == 0x14u);
    existing[38] = 0x39u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::UnsupportedEvent);
    existing[37] = 0x15u;
    existing[38] = 0x38u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::UnsupportedEvent);
    existing[37] = 0x28u;
    existing[38] = 1u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::UnsupportedEvent);
    existing[38] = 0u;
    existing[34] = 0x8000u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::InvalidAddress);
    existing[34] = savedExisting[34];
    existing[32] = 0u;
    assert(inspectExistingGnmTerminalTail(existing.data(), existing.size()).error == GnmExistingTerminalError::InvalidInput);
    assert(inspectExistingGnmTerminalTail(nullptr, 64u).error == GnmExistingTerminalError::InvalidInput);
}
