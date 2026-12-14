#include "platform/ps4/display/ingame/GnmTerminalFenceTail.hpp"

#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::size_t TailWords = 64u;
constexpr std::size_t TailBytes = TailWords * sizeof(std::uint32_t);
constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;
constexpr std::uint32_t BasicFlipMarker = 0x68750777u;
constexpr std::uint32_t ConfirmedWriteMarker = 0x68750781u;
constexpr std::uint32_t EopEventId = 0x28u;

bool overlaps(const void* first, const void* second) {
    const auto a = reinterpret_cast<std::uintptr_t>(first);
    const auto b = reinterpret_cast<std::uintptr_t>(second);
    if (a <= b) return b - a < TailBytes;
    return a - b < TailBytes;
}

}

GnmTerminalFenceTailResult makeGnmTerminalFenceTail(const std::uint32_t* original, std::size_t wordCount, std::uint64_t fenceAddress, std::uint32_t token, std::uint32_t* output) {
    if (!original || !output || wordCount != TailWords || (reinterpret_cast<std::uintptr_t>(original) & 3u) || (reinterpret_cast<std::uintptr_t>(output) & 3u)) return {GnmTerminalFenceTailError::InvalidInput, 0u, 0u};
    if (overlaps(original, output)) return {GnmTerminalFenceTailError::OverlappingBuffers, 0u, 0u};
    const GnmFlipTailResult tail = locateGnmFlipTail(original, wordCount);
    if (!tail) return {GnmTerminalFenceTailError::InvalidInput, 0u, 0u};
    if (original[1] != BasicFlipMarker) return {GnmTerminalFenceTailError::UnsupportedMarker, 0u, 0u};
    if (fenceAddress < 0x10000u || fenceAddress >= MaximumGpuAddress || (fenceAddress & 7u) || fenceAddress > MaximumGpuAddress - sizeof(std::uint32_t) || !token) return {GnmTerminalFenceTailError::InvalidFence, 0u, 0u};

    // In saved libSceGnmDriverForNeoMode SHA-256 9a217b4adbc1d654b49895cb95508c8bdabe6cd204759885c9ceae6c451f10f5,
    // RVA 0x0E08-0x0E1F emits the same flip-label prefix for 0x77 and 0x81. RVA 0x0F05-0x0F61
    // replaces the 0x81 NOP suffix with a 32-bit write-confirmed EVENT_WRITE_EOP.
    std::memcpy(output, original, TailBytes);
    output[1] = ConfirmedWriteMarker;
    output[2] = static_cast<std::uint32_t>(fenceAddress);
    output[3] = static_cast<std::uint32_t>(fenceAddress >> 32);
    output[4] = token;
    output[5] = EopEventId;
    output[6] = 0u;
    return {GnmTerminalFenceTailError::None, fenceAddress, token};
}

}
