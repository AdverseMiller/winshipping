#include "platform/ps4/display/ingame/GnmTerminalPacketMaterialization.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::size_t TailWords = 64u;
constexpr std::size_t MaximumSuffixWords = 128u;
constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;

bool overlapsFence(std::uint64_t commandAddress, std::uint64_t commandBytes, std::uint64_t fenceAddress) {
    if (!commandBytes) return false;
    if (commandAddress >= MaximumGpuAddress || commandBytes > MaximumGpuAddress - commandAddress) return true;
    if (commandAddress <= fenceAddress) return fenceAddress - commandAddress < commandBytes;
    return commandAddress - fenceAddress < sizeof(std::uint32_t);
}


}

GnmTerminalPacketResult materializeGnmPacketWithTerminalFence(const GnmIntegratedPacketInput& input, std::uint64_t fenceAddress, std::uint32_t token) {
    if (!input.metadata.finalDirectSuffix || input.metadata.suffixWords < TailWords || input.metadata.suffixWords > MaximumSuffixWords || (reinterpret_cast<std::uintptr_t>(input.metadata.finalDirectSuffix) & 3u)) return {};
    const GnmIntegratedResult planned = planIntegratedGnmSubmit(input.metadata);
    if (!planned) return {{{}, GnmIntegratedPacketError::PlanRejected, planned.error}, GnmTerminalFenceTailError::InvalidInput, GnmTerminalPacketError::PacketRejected, 0u, 0u};
    std::array<std::uint32_t, MaximumSuffixWords> copiedSuffix{};
    std::array<std::uint32_t, TailWords> transformedTail{};
    std::memcpy(copiedSuffix.data(), input.metadata.finalDirectSuffix, static_cast<std::size_t>(input.metadata.suffixWords) * sizeof(std::uint32_t));
    const std::size_t tailStart = input.metadata.suffixWords - TailWords;
    const GnmTerminalFenceTailResult transformed = makeGnmTerminalFenceTail(copiedSuffix.data() + tailStart, TailWords, fenceAddress, token, transformedTail.data());
    if (!transformed) return {{}, transformed.error, GnmTerminalPacketError::TailRejected, 0u, 0u};
    for (std::uint32_t index = 0; index < input.metadata.count; ++index) {
        if (overlapsFence(input.metadata.direct[index].address, input.metadata.direct[index].byteCount, fenceAddress)) return {{}, GnmTerminalFenceTailError::None, GnmTerminalPacketError::FenceOverlapsCommand, 0u, 0u};
        if (input.metadata.compute && overlapsFence(input.metadata.compute[index].address, input.metadata.compute[index].byteCount, fenceAddress)) return {{}, GnmTerminalFenceTailError::None, GnmTerminalPacketError::FenceOverlapsCommand, 0u, 0u};
    }
    if (overlapsFence(input.overlayAddress, static_cast<std::uint64_t>(planned.plan.overlayTotalWords) * sizeof(std::uint32_t), fenceAddress)) return {{}, GnmTerminalFenceTailError::None, GnmTerminalPacketError::FenceOverlapsCommand, 0u, 0u};
    std::memcpy(copiedSuffix.data() + tailStart, transformedTail.data(), TailWords * sizeof(std::uint32_t));
    GnmIntegratedPacketInput copiedInput = input;
    copiedInput.metadata.finalDirectSuffix = copiedSuffix.data();
    GnmIntegratedPacketResult materialized = materializeIntegratedGnmPacket(copiedInput);
    if (!materialized) return {materialized, GnmTerminalFenceTailError::None, GnmTerminalPacketError::PacketRejected, 0u, 0u};
    return {materialized, GnmTerminalFenceTailError::None, GnmTerminalPacketError::None, transformed.fenceAddress, transformed.token};
}

}
