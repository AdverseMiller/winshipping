#include "platform/ps4/display/ingame/GnmTerminalPacketMaterialization.hpp"
#include "platform/ps4/display/ingame/GnmDescriptors.hpp"

#include <array>
#include <cassert>
#include <cstdint>

using namespace Winshipping::Ps4::Ingame;

namespace {

constexpr std::uint64_t FenceAddress = 0x500000u;
constexpr std::uint32_t Token = 0xA5A51234u;
constexpr std::uint32_t Sentinel = 0xDEADBEEFu;

bool unchanged(const std::array<std::uint32_t, 80>& output) {
    for (std::uint32_t word : output) if (word != Sentinel) return false;
    return true;
}

}

int main() {
    std::array<GnmCommandView, MaximumIntegratedBuffers> direct{{{0x100000u, 384u}}};
    std::array<GnmCommandView, MaximumIntegratedBuffers> compute{{{0x300000u, 64u}}};
    std::array<std::uint32_t, 96> originalSuffix{};
    for (std::size_t index = 0; index < 32u; ++index) originalSuffix[index] = static_cast<std::uint32_t>(index + 1u);
    originalSuffix[32] = 0xC03E1000u;
    originalSuffix[33] = 0x68750777u;
    const auto savedSuffix = originalSuffix;
    std::array<std::uint32_t, 16> body{};
    body.fill(0x12345678u);
    std::array<std::uint32_t, 80> output{};
    output.fill(Sentinel);
    GnmIntegratedPacketInput input{{direct.data(), compute.data(), 1u, originalSuffix.data(), static_cast<std::uint32_t>(originalSuffix.size()), SdrTenBitVideoOutFormat, static_cast<std::uint32_t>(body.size()), static_cast<std::uint32_t>(output.size())}, body.data(), 0x200000u, output.data()};

    const GnmIntegratedPacketResult ordinary = materializeIntegratedGnmPacket(input);
    assert(ordinary && ordinary.packet.count == 2u && ordinary.packet.overlayIndex == 1u);
    assert(output[body.size() + 1u] == 0x68750777u && originalSuffix == savedSuffix);

    output.fill(Sentinel);
    const GnmTerminalPacketResult fenced = materializeGnmPacketWithTerminalFence(input, FenceAddress, Token);
    assert(fenced && fenced.fenceAddress == FenceAddress && fenced.token == Token);
    assert(fenced.materialized.packet.count == ordinary.packet.count && fenced.materialized.packet.overlayIndex == ordinary.packet.overlayIndex);
    assert(fenced.materialized.packet.directAddresses == ordinary.packet.directAddresses && fenced.materialized.packet.directBytes == ordinary.packet.directBytes);
    for (std::size_t index = 0; index < body.size(); ++index) assert(output[index] == body[index]);
    assert(output[body.size()] == 0xC03E1000u && output[body.size() + 1u] == 0x68750781u);
    assert(output[body.size() + 2u] == static_cast<std::uint32_t>(FenceAddress) && output[body.size() + 3u] == static_cast<std::uint32_t>(FenceAddress >> 32));
    assert(output[body.size() + 4u] == Token && output[body.size() + 5u] == 0x28u && output[body.size() + 6u] == 0u);
    for (std::size_t index = 7u; index < 64u; ++index) assert(output[body.size() + index] == originalSuffix[32u + index]);
    assert(originalSuffix == savedSuffix && direct[0].byteCount == 384u);

    output.fill(Sentinel);
    assert(materializeGnmPacketWithTerminalFence(input, FenceAddress + 4u, Token).tailError == GnmTerminalFenceTailError::InvalidFence && unchanged(output));
    assert(materializeGnmPacketWithTerminalFence(input, FenceAddress, 0u).tailError == GnmTerminalFenceTailError::InvalidFence && unchanged(output));
    assert(materializeGnmPacketWithTerminalFence(input, direct[0].address, Token).error == GnmTerminalPacketError::FenceOverlapsCommand && unchanged(output));
    assert(materializeGnmPacketWithTerminalFence(input, compute[0].address, Token).error == GnmTerminalPacketError::FenceOverlapsCommand && unchanged(output));
    assert(materializeGnmPacketWithTerminalFence(input, input.overlayAddress, Token).error == GnmTerminalPacketError::FenceOverlapsCommand && unchanged(output));
    originalSuffix[33] = 0x68750780u;
    assert(materializeGnmPacketWithTerminalFence(input, FenceAddress, Token).tailError == GnmTerminalFenceTailError::UnsupportedMarker && unchanged(output));
    originalSuffix[33] = 0x68750777u;
    input.overlayAddress = direct[0].address;
    const GnmTerminalPacketResult overlapping = materializeGnmPacketWithTerminalFence(input, FenceAddress, Token);
    assert(!overlapping && overlapping.error == GnmTerminalPacketError::PacketRejected && overlapping.materialized.error == GnmIntegratedPacketError::OverlappingGameBuffer && overlapping.fenceAddress == 0u && unchanged(output));
    input.overlayAddress = 0x200000u;
    input.metadata.suffixWords = 129u;
    assert(!materializeGnmPacketWithTerminalFence(input, FenceAddress, Token) && unchanged(output));
    assert(originalSuffix == savedSuffix);
    std::array<std::uint32_t, 96> existingSuffix = savedSuffix;
    existingSuffix[33] = 0x68750781u;
    existingSuffix[34] = static_cast<std::uint32_t>(FenceAddress);
    existingSuffix[35] = static_cast<std::uint32_t>(FenceAddress >> 32);
    existingSuffix[36] = Token;
    existingSuffix[37] = 0x28u;
    existingSuffix[38] = 0u;
    const auto savedExistingSuffix = existingSuffix;
    input.metadata.finalDirectSuffix = existingSuffix.data();
    input.metadata.suffixWords = static_cast<std::uint32_t>(existingSuffix.size());
    output.fill(Sentinel);
    const GnmIntegratedPacketResult unchangedGameTail = materializeIntegratedGnmPacket(input);
    assert(unchangedGameTail && existingSuffix == savedExistingSuffix);
    for (std::size_t index = 0; index < 64u; ++index) assert(output[body.size() + index] == existingSuffix[32u + index]);
}
