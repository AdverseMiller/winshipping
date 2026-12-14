#include "platform/ps4/display/ingame/GnmFlipTailObservation.hpp"

#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::size_t TailWords = 64u;
constexpr std::uint32_t PatchedWriteData = 0xC0033700u;
constexpr std::uint32_t PatchedFlipMarker = 0x68750776u;
constexpr std::uint32_t EventWriteEop = 0xC0044700u;
constexpr std::uint64_t GpuAddressLimit = 1ull << 48;

// Saved libSceGnmDriverForNeoMode.sprx SHA-256 9a217b4adbc1d654b49895cb95508c8bdabe6cd204759885c9ceae6c451f10f5:
// helper RVA 0x0DFB–0x0E1F writes the prefix; RVAs 0x0E63–0x0F61 handle the marker-specific suffix.

bool validAddress(std::uint64_t address, std::uint64_t alignment) { return address >= 0x10000u && address < GpuAddressLimit && !(address & (alignment - 1u)); }

std::uint64_t addressFromWords(std::uint32_t low, std::uint32_t high) { return static_cast<std::uint64_t>(high) << 32 | low; }

std::uint32_t expectedEvent(std::uint32_t first, std::uint32_t second) { return 0x500u | (first & 0x3fu) | ((second & 0x3fu) << 12); }

GnmFlipTailPatchObservation fail(GnmFlipTailPatchError error, std::uint32_t marker = 0u) { return {error, GnmTailEndPacketKind::None, marker, 0u, 0u, 0u}; }

}

GnmFlipTailPatchObservation observeGnmFlipTailPatch(const std::uint32_t* before, const std::uint32_t* after, std::size_t wordCount) {
    if (!before || !after || wordCount != TailWords || (reinterpret_cast<std::uintptr_t>(before) & 3u) || (reinterpret_cast<std::uintptr_t>(after) & 3u)) return fail(GnmFlipTailPatchError::InvalidInput);
    if (!locateGnmFlipTail(before, wordCount)) return fail(GnmFlipTailPatchError::MissingPrepareFlip);

    const std::uint32_t marker = before[1];
    const std::uint32_t patchedHeader = marker == 0x68750777u ? 0xC0391000u : marker == 0x68750778u ? 0xC0341000u : 0xC0331000u;
    const std::uint64_t bufferLabelAddress = addressFromWords(after[2], after[3]);
    if (after[0] != PatchedWriteData || after[1] != 0x500u || after[4] != 1u || after[5] != patchedHeader || after[6] != PatchedFlipMarker || !validAddress(bufferLabelAddress, 8u)) return fail(GnmFlipTailPatchError::UnexpectedDriverPatch, marker);
    for (std::size_t word = 7u; word < 58u; ++word) {
        if (after[word] != before[word]) return fail(GnmFlipTailPatchError::UnexpectedDriverPatch, marker);
    }

    if (marker == 0x68750777u) {
        for (std::size_t word = 58u; word < TailWords; ++word) {
            if (after[word] != before[word]) return fail(GnmFlipTailPatchError::UnexpectedDriverPatch, marker);
        }
        return {GnmFlipTailPatchError::None, GnmTailEndPacketKind::None, marker, bufferLabelAddress, 0u, 0u};
    }
    if (marker == 0x68750778u) {
        const std::uint64_t terminalAddress = addressFromWords(before[2] & ~3u, before[3]);
        if (!validAddress(terminalAddress, 4u) || after[58] != before[58] || after[59] != PatchedWriteData || after[60] != 0x500u || after[61] != (before[2] & ~3u) || after[62] != before[3] || after[63] != before[4]) return fail(GnmFlipTailPatchError::UnexpectedDriverPatch, marker);
        // WRITE_DATA with DST_SEL(5) and no WR_CONFIRM is an asynchronous write, not a completion fence.
        return {GnmFlipTailPatchError::None, GnmTailEndPacketKind::AsyncWriteData32, marker, bufferLabelAddress, terminalAddress, before[4]};
    }

    if (marker == 0x68750780u) {
        if (after[58] != EventWriteEop || after[59] != expectedEvent(before[5], before[6]) || after[60] || after[61] != 0x01000000u || after[62] || after[63]) return fail(GnmFlipTailPatchError::UnexpectedDriverPatch, marker);
        return {GnmFlipTailPatchError::None, GnmTailEndPacketKind::InterruptOnlyEop, marker, bufferLabelAddress, 0u, 0u};
    }
    if (marker == 0x68750781u) {
        const std::uint64_t terminalAddress = addressFromWords(before[2] & ~3u, before[3] & 0xffffu);
        if (!validAddress(terminalAddress, 4u) || after[58] != EventWriteEop || after[59] != expectedEvent(before[5], before[6]) || after[60] != (before[2] & ~3u) || after[61] != (0x22000000u | (before[3] & 0xffffu)) || after[62] != before[4] || after[63]) return fail(GnmFlipTailPatchError::UnexpectedDriverPatch, marker);
        return {GnmFlipTailPatchError::None, GnmTailEndPacketKind::WriteConfirmedEop32, marker, bufferLabelAddress, terminalAddress, before[4]};
    }
    return fail(GnmFlipTailPatchError::MissingPrepareFlip, marker);
}

}
