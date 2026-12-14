#include "platform/ps4/display/ingame/GnmIntegratedPacket.hpp"
#include "platform/ps4/display/ingame/GnmDescriptors.hpp"

#include <array>
#include <cassert>
#include <cstdint>

using namespace Winshipping::Ps4::Ingame;

namespace {

void placeTail(std::uint32_t* words, std::uint32_t start, std::uint32_t length) {
    words[start] = 0xC0001000u | ((length - 2u) << 16);
    words[start + 1u] = 0x68750777u;
}

bool allSentinel(const std::array<std::uint32_t, 153>& words) {
    for (std::uint32_t word : words) if (word != 0xDEADBEEFu) return false;
    return true;
}

}

int main() {
    std::array<GnmCommandView, MaximumIntegratedBuffers> direct{{{0x100000u, 256u}, {0x200000u, 384u}}};
    std::array<GnmCommandView, MaximumIntegratedBuffers> compute{{{0x300000u, 64u}, {0u, 0u}}};
    std::array<std::uint32_t, 96> suffix{};
    placeTail(suffix.data(), 32u, 64u);
    std::array<std::uint32_t, 89> body{};
    for (std::uint32_t index = 0; index < body.size(); ++index) body[index] = index + 1u;
    std::array<std::uint32_t, 153> output{};
    output.fill(0xDEADBEEFu);
    GnmIntegratedPacketInput input{{direct.data(), compute.data(), 2u, suffix.data(), 96u, SdrTenBitVideoOutFormat, static_cast<std::uint32_t>(body.size()), static_cast<std::uint32_t>(output.size())}, body.data(), 0x400000u, output.data()};
    const auto appended = materializeIntegratedGnmPacket(input);
    assert(appended && appended.packet.count == 3u && appended.packet.overlayIndex == 2u && appended.packet.overlayWordCount == output.size() && appended.packet.hasComputeArrays);
    assert(appended.packet.directAddresses[0] == direct[0].address && appended.packet.directBytes[0] == direct[0].byteCount && appended.packet.computeAddresses[0] == compute[0].address && appended.packet.computeBytes[0] == compute[0].byteCount);
    assert(appended.packet.directAddresses[1] == direct[1].address && appended.packet.directBytes[1] == 128u && appended.packet.computeBytes[1] == 0u);
    assert(appended.packet.directAddresses[2] == input.overlayAddress && appended.packet.directBytes[2] == output.size() * 4u && appended.packet.computeAddresses[2] == 0u && appended.packet.computeBytes[2] == 0u);
    for (std::uint32_t index = 0; index < body.size(); ++index) assert(output[index] == body[index]);
    for (std::uint32_t index = 0; index < 64u; ++index) assert(output[body.size() + index] == suffix[32u + index]);
    assert(direct[1].byteCount == 384u && suffix[32] == 0xC03E1000u);

    output.fill(0xDEADBEEFu);
    input.overlayAddress = direct[1].address;
    assert(materializeIntegratedGnmPacket(input).error == GnmIntegratedPacketError::OverlappingGameBuffer && allSentinel(output));
    input.overlayAddress = 0x400001u;
    assert(materializeIntegratedGnmPacket(input).error == GnmIntegratedPacketError::InvalidOverlayAddress && allSentinel(output));
    input.overlayAddress = 0x400000u;
    input.metadata.overlayCapacityWords = 152u;
    const auto shortCapacity = materializeIntegratedGnmPacket(input);
    assert(shortCapacity.error == GnmIntegratedPacketError::PlanRejected && shortCapacity.planError == GnmIntegratedError::OverlayCapacity && allSentinel(output));
    input.metadata.overlayCapacityWords = static_cast<std::uint32_t>(output.size());
    suffix[33] = 0u;
    const auto missingTail = materializeIntegratedGnmPacket(input);
    assert(missingTail.error == GnmIntegratedPacketError::PlanRejected && missingTail.planError == GnmIntegratedError::MissingTail && allSentinel(output));
    suffix[33] = 0x68750777u;
    placeTail(body.data(), 25u, 64u);
    assert(materializeIntegratedGnmPacket(input).error == GnmIntegratedPacketError::OverlayContainsTail && allSentinel(output));
    for (std::uint32_t index = 0; index < body.size(); ++index) body[index] = index + 1u;

    std::array<std::uint32_t, 64> tailOnlySuffix{};
    placeTail(tailOnlySuffix.data(), 0u, 64u);
    direct[1].byteCount = 256u;
    input.metadata.finalDirectSuffix = tailOnlySuffix.data();
    input.metadata.suffixWords = static_cast<std::uint32_t>(tailOnlySuffix.size());
    input.metadata.compute = nullptr;
    output.fill(0xDEADBEEFu);
    const auto replaced = materializeIntegratedGnmPacket(input);
    assert(replaced && replaced.packet.count == 2u && replaced.packet.overlayIndex == 1u && !replaced.packet.hasComputeArrays);
    assert(replaced.packet.directAddresses[0] == direct[0].address && replaced.packet.directBytes[0] == direct[0].byteCount);
    assert(replaced.packet.directAddresses[1] == input.overlayAddress && replaced.packet.directBytes[1] == output.size() * 4u);
    for (std::uint32_t index = 0; index < 64u; ++index) assert(output[body.size() + index] == tailOnlySuffix[index]);
    assert(direct[1].address == 0x200000u && direct[1].byteCount == 256u);

    for (std::uint32_t index = 0; index < body.size(); ++index) output[index] = body[index];
    input.overlayBody = output.data();
    const auto inPlace = materializeIntegratedGnmPacket(input);
    assert(inPlace);
    for (std::uint32_t index = 0; index < body.size(); ++index) assert(output[index] == body[index]);
    for (std::uint32_t index = 0; index < 64u; ++index) assert(output[body.size() + index] == tailOnlySuffix[index]);
}
