#include "platform/ps4/display/ingame/GnmFlipTail.hpp"
#include "platform/ps4/display/ingame/GnmFlipTailObservation.hpp"

#include <array>
#include <cassert>
#include <cstdint>

using Winshipping::Ps4::Ingame::GnmFlipTailPatchError;
using Winshipping::Ps4::Ingame::GnmTailEndPacketKind;
using Winshipping::Ps4::Ingame::inspectExistingGnmTerminalTail;
using Winshipping::Ps4::Ingame::observeGnmFlipTailPatch;

namespace {

using Tail = std::array<std::uint32_t, 64>;

Tail original(std::uint32_t marker) {
    Tail words{};
    words[0] = 0xC03E1000u;
    words[1] = marker;
    words[2] = 0x12340003u;
    words[3] = 0x45670001u;
    words[4] = 0xDEADBEEFu;
    words[5] = 0x123u;
    words[6] = 0x255u;
    words[20] = 0xBADCAFEu;
    words[58] = 0xC0044700u;
    if (marker == 0x68750778u) {
        words[2] &= ~3u;
        words[3] = 1u;
    }
    return words;
}

Tail patched(const Tail& before) {
    Tail words = before;
    words[0] = 0xC0033700u;
    words[1] = 0x500u;
    words[2] = 0x23450000u;
    words[3] = 0x12u;
    words[4] = 1u;
    words[5] = before[1] == 0x68750777u ? 0xC0391000u : before[1] == 0x68750778u ? 0xC0341000u : 0xC0331000u;
    words[6] = 0x68750776u;
    if (before[1] == 0x68750778u) {
        words[59] = 0xC0033700u;
        words[60] = 0x500u;
        words[61] = before[2] & ~3u;
        words[62] = before[3];
        words[63] = before[4];
    }
    if (before[1] == 0x68750780u || before[1] == 0x68750781u) {
        words[58] = 0xC0044700u;
        words[59] = 0x500u | (before[5] & 0x3fu) | ((before[6] & 0x3fu) << 12);
        words[60] = before[1] == 0x68750781u ? (before[2] & ~3u) : 0u;
        words[61] = before[1] == 0x68750781u ? (0x22000000u | (before[3] & 0xffffu)) : 0x01000000u;
        words[62] = before[1] == 0x68750781u ? before[4] : 0u;
        words[63] = 0u;
    }
    return words;
}

}

int main() {
    for (std::uint32_t marker : {0x68750777u, 0x68750778u, 0x68750780u, 0x68750781u}) {
        const Tail before = original(marker);
        const Tail after = patched(before);
        const auto observation = observeGnmFlipTailPatch(before.data(), after.data(), before.size());
        assert(observation);
        assert(observation.marker == marker);
        assert(observation.bufferLabelAddress == 0x1223450000ull);
        if (marker == 0x68750781u) {
            assert(observation.endPacket == GnmTailEndPacketKind::WriteConfirmedEop32);
            assert(observation.terminalWriteAddress == 0x112340000ull);
            assert(observation.terminalWriteValue == 0xDEADBEEFu);
        } else if (marker == 0x68750778u) {
            assert(observation.endPacket == GnmTailEndPacketKind::AsyncWriteData32);
            assert(observation.terminalWriteAddress == 0x112340000ull);
            assert(observation.terminalWriteValue == 0xDEADBEEFu);
        } else {
            assert(observation.endPacket == (marker == 0x68750780u ? GnmTailEndPacketKind::InterruptOnlyEop : GnmTailEndPacketKind::None));
            assert(observation.terminalWriteAddress == 0u);
            assert(observation.terminalWriteValue == 0u);
        }
    }

    Tail before = original(0x68750781u);
    Tail after = patched(before);
    assert(observeGnmFlipTailPatch(nullptr, after.data(), after.size()).error == GnmFlipTailPatchError::InvalidInput);
    assert(observeGnmFlipTailPatch(before.data(), after.data(), after.size() - 1u).error == GnmFlipTailPatchError::InvalidInput);
    before[0] = 0u;
    assert(observeGnmFlipTailPatch(before.data(), after.data(), after.size()).error == GnmFlipTailPatchError::MissingPrepareFlip);
    before[0] = 0xC03E1000u;
    after[58] = 0u;
    assert(observeGnmFlipTailPatch(before.data(), after.data(), after.size()).error == GnmFlipTailPatchError::UnexpectedDriverPatch);
    after = patched(before);
    after[62] ^= 1u;
    assert(observeGnmFlipTailPatch(before.data(), after.data(), after.size()).error == GnmFlipTailPatchError::UnexpectedDriverPatch);
    after = patched(before);
    after[2] = 0u;
    after[3] = 0u;
    assert(observeGnmFlipTailPatch(before.data(), after.data(), after.size()).error == GnmFlipTailPatchError::UnexpectedDriverPatch);
    after = patched(before);
    after[20] ^= 1u;
    assert(observeGnmFlipTailPatch(before.data(), after.data(), after.size()).error == GnmFlipTailPatchError::UnexpectedDriverPatch);

    before = original(0x68750780u);
    after = patched(before);
    after[61] = 0x22000000u;
    assert(observeGnmFlipTailPatch(before.data(), after.data(), after.size()).error == GnmFlipTailPatchError::UnexpectedDriverPatch);

    // target PID 154, first submit: exact 64-word pre/post tail captured read-only on PS4 14.02.
    Tail observedBefore{};
    observedBefore[0] = 0xC03E1000u;
    observedBefore[1] = 0x68750781u;
    observedBefore[2] = 0x08000000u;
    observedBefore[3] = 0x36u;
    observedBefore[4] = 0x3u;
    observedBefore[5] = 0x14u;
    observedBefore[6] = 0x38u;
    const auto observedCandidate = inspectExistingGnmTerminalTail(observedBefore.data(), observedBefore.size());
    assert(observedCandidate && observedCandidate.candidate.address == 0x3608000000ull && observedCandidate.candidate.token == 0x3u && observedCandidate.candidate.event == 0x14u);
    Tail observedAfter{};
    observedAfter[0] = 0xC0033700u;
    observedAfter[1] = 0x500u;
    observedAfter[2] = 0x0060C0A0u;
    observedAfter[3] = 0x2u;
    observedAfter[4] = 0x1u;
    observedAfter[5] = 0xC0331000u;
    observedAfter[6] = 0x68750776u;
    observedAfter[58] = 0xC0044700u;
    observedAfter[59] = 0x00038514u;
    observedAfter[60] = 0x08000000u;
    observedAfter[61] = 0x22000036u;
    observedAfter[62] = 0x3u;
    const auto observedPatch = observeGnmFlipTailPatch(observedBefore.data(), observedAfter.data(), observedBefore.size());
    assert(observedPatch && observedPatch.endPacket == GnmTailEndPacketKind::WriteConfirmedEop32 && observedPatch.terminalWriteAddress == 0x3608000000ull && observedPatch.terminalWriteValue == 0x3u);
    observedAfter[59] ^= 1u;
    assert(observeGnmFlipTailPatch(observedBefore.data(), observedAfter.data(), observedBefore.size()).error == GnmFlipTailPatchError::UnexpectedDriverPatch);
}
