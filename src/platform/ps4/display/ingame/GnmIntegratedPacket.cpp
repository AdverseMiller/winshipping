#include "platform/ps4/display/ingame/GnmIntegratedPacket.hpp"

#include "platform/ps4/display/ingame/GnmFlipTail.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;
constexpr std::uint32_t MaximumSuffixWords = 128;

GnmIntegratedPacketResult fail(GnmIntegratedPacketError error, GnmIntegratedError planError = GnmIntegratedError::None) { return {{}, error, planError}; }

bool overlaps(std::uint64_t first, std::uint64_t firstBytes, std::uint64_t second, std::uint64_t secondBytes) { return firstBytes && secondBytes && first < second + secondBytes && second < first + firstBytes; }

}

GnmIntegratedPacketResult materializeIntegratedGnmPacket(const GnmIntegratedPacketInput& input) {
    if (!input.metadata.finalDirectSuffix || !input.metadata.overlayWords || input.metadata.suffixWords > MaximumSuffixWords || !input.overlayBody || !input.overlayDestination || (reinterpret_cast<std::uintptr_t>(input.overlayBody) & 3u) || (reinterpret_cast<std::uintptr_t>(input.overlayDestination) & 3u)) return fail(GnmIntegratedPacketError::InvalidInput);
    std::array<std::uint32_t, MaximumSuffixWords> copiedSuffix{};
    std::memcpy(copiedSuffix.data(), input.metadata.finalDirectSuffix, static_cast<std::size_t>(input.metadata.suffixWords) * sizeof(std::uint32_t));
    GnmIntegratedInput metadata = input.metadata;
    metadata.finalDirectSuffix = copiedSuffix.data();
    const auto planned = planIntegratedGnmSubmit(metadata);
    if (!planned) return fail(GnmIntegratedPacketError::PlanRejected, planned.error);
    const std::uint64_t outputBytes = static_cast<std::uint64_t>(planned.plan.overlayTotalWords) * sizeof(std::uint32_t);
    if (!input.overlayAddress || (input.overlayAddress & 255u) || input.overlayAddress >= MaximumGpuAddress || outputBytes > MaximumGpuAddress - input.overlayAddress) return fail(GnmIntegratedPacketError::InvalidOverlayAddress);
    for (std::uint32_t index = 0; index < metadata.count; ++index) {
        if (overlaps(input.overlayAddress, outputBytes, metadata.direct[index].address, metadata.direct[index].byteCount)) return fail(GnmIntegratedPacketError::OverlappingGameBuffer);
        if (metadata.compute && overlaps(input.overlayAddress, outputBytes, metadata.compute[index].address, metadata.compute[index].byteCount)) return fail(GnmIntegratedPacketError::OverlappingGameBuffer);
    }
    if (metadata.overlayWords >= 64u && locateGnmFlipTail(input.overlayBody, metadata.overlayWords)) return fail(GnmIntegratedPacketError::OverlayContainsTail);

    GnmIntegratedPacket packet{};
    packet.count = planned.plan.count;
    packet.overlayIndex = planned.plan.overlayIndex;
    packet.overlayWordCount = planned.plan.overlayTotalWords;
    packet.hasComputeArrays = metadata.compute != nullptr;
    for (std::uint32_t index = 0; index < metadata.count; ++index) {
        packet.directAddresses[index] = metadata.direct[index].address;
        packet.directBytes[index] = planned.plan.buffers[index].directBytes;
        if (metadata.compute) {
            packet.computeAddresses[index] = metadata.compute[index].address;
            packet.computeBytes[index] = metadata.compute[index].byteCount;
        }
    }
    packet.directAddresses[packet.overlayIndex] = input.overlayAddress;
    packet.directBytes[packet.overlayIndex] = planned.plan.buffers[packet.overlayIndex].directBytes;
    packet.computeAddresses[packet.overlayIndex] = 0;
    packet.computeBytes[packet.overlayIndex] = 0;

    const std::size_t bodyBytes = static_cast<std::size_t>(metadata.overlayWords) * sizeof(std::uint32_t);
    const std::size_t tailBytes = static_cast<std::size_t>(planned.plan.tailWords) * sizeof(std::uint32_t);
    const std::size_t suffixStart = metadata.suffixWords - planned.plan.tailWords;
    std::array<std::uint32_t, MaximumSuffixWords> copiedTail{};
    std::memcpy(copiedTail.data(), copiedSuffix.data() + suffixStart, tailBytes);
    std::memmove(input.overlayDestination, input.overlayBody, bodyBytes);
    // The body's EOP label precedes this mandatory terminal tail; it cannot prove tail or scanout retirement.
    std::memcpy(input.overlayDestination + metadata.overlayWords, copiedTail.data(), tailBytes);
    return {packet, GnmIntegratedPacketError::None, GnmIntegratedError::None};
}

}
