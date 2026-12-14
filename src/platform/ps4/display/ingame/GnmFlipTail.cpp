#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::size_t TailWords = 64;
constexpr std::uint32_t PrepareFlipHeader = 0xC03E1000u;
constexpr std::uint32_t ConfirmedWriteMarker = 0x68750781u;
constexpr std::uint32_t BottomOfPipeEvent = 0x28u;
constexpr std::uint32_t ObservedTargetEvent = 0x14u;
constexpr std::uint32_t ObservedTargetEventControl = 0x38u;
constexpr std::uint64_t GpuAddressLimit = 1ull << 48;

// The saved driver accepts both six-bit event inputs. Keep the copied game-tail
// inspector limited to the synthetic fixture pair and the exact live pair;
// neither pair supplies a trusted retirement signal for the overlay.
bool supportedExistingEvent(std::uint32_t event, std::uint32_t control) { return (event == BottomOfPipeEvent && control == 0u) || (event == ObservedTargetEvent && control == ObservedTargetEventControl); }

bool validPrepareFlipMarker(const std::uint32_t* words, std::size_t start) {
    switch (words[start + 1u]) {
        case 0x68750777u:
        case 0x68750780u:
        case 0x68750781u: return true;
        case 0x68750778u: return (words[start + 2u] & 3u) == 0u;
        default: return false;
    }
}

}

GnmFlipTailResult locateGnmFlipTail(const std::uint32_t* words, std::size_t wordCount) {
    if (!words || wordCount < TailWords || (reinterpret_cast<std::uintptr_t>(words) & (alignof(std::uint32_t) - 1u))) return {{}, GnmFlipTailError::InvalidInput};
    const std::size_t start = wordCount - TailWords;
    if (words[start] != PrepareFlipHeader || !validPrepareFlipMarker(words, start)) return {{}, GnmFlipTailError::Missing};
    return {{start, TailWords, start == 0u}, GnmFlipTailError::None};
}

GnmExistingTerminalResult inspectExistingGnmTerminalTail(const std::uint32_t* words, std::size_t wordCount) {
    const GnmFlipTailResult tail = locateGnmFlipTail(words, wordCount);
    if (!tail) return {{}, GnmExistingTerminalError::InvalidInput};
    const std::size_t start = tail.tail.startWord;
    if (words[start + 1u] != ConfirmedWriteMarker) return {{}, GnmExistingTerminalError::UnsupportedMarker};
    const std::uint64_t address = static_cast<std::uint64_t>(words[start + 3u] & 0xffffu) << 32u | (words[start + 2u] & ~3u);
    if (address < 0x10000u || address >= GpuAddressLimit || address > GpuAddressLimit - sizeof(std::uint32_t)) return {{}, GnmExistingTerminalError::InvalidAddress};
    if (!words[start + 4u]) return {{}, GnmExistingTerminalError::InvalidToken};
    if (!supportedExistingEvent(words[start + 5u], words[start + 6u])) return {{}, GnmExistingTerminalError::UnsupportedEvent};
    return {{start, address, words[start + 4u], words[start + 5u]}, GnmExistingTerminalError::None};
}

}
