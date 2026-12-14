#include "platform/ps4/display/ingame/GnmIntegratedOverlay.hpp"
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

template <std::size_t Count>
bool allSentinel(const std::array<std::uint32_t, Count>& words) {
    for (std::uint32_t word : words) if (word != 0xDEADBEEFu) return false;
    return true;
}

}

int main() {
    std::array<GnmCommandView, MaximumIntegratedBuffers> direct{{{0x100000u, 256u}, {0x200000u, 384u}}};
    std::array<GnmCommandView, MaximumIntegratedBuffers> compute{{{0x300000u, 64u}, {0u, 0u}}};
    std::array<std::uint32_t, 96> suffix{};
    placeTail(suffix.data(), 32u, 64u);
    std::array<std::uint32_t, 153> output{};
    output.fill(0xDEADBEEFu);

    GnmIntegratedOverlayInput input{};
    input.body.submissionPath = GnmSubmissionPath::IntegratedSubmitAndFlip;
    input.body.destinationAddress = 0x20c0000000ull;
    input.body.destinationBytes = 1920ull * 1088u * 4u;
    input.body.shaderAddress = 0x2100000000ull;
    input.body.shaderBytes = 512u;
    input.body.tableAddress = 0x2100010000ull;
    input.body.tableBytes = 0x230u;
    input.body.fenceAddress = 0x2100011000ull;
    input.body.fenceBytes = 16u;
    input.body.ticket = {0u, 17u, 7u};
    input.body.dispatchGroupsX = 3u;
    input.body.dispatchGroupsY = 2u;
    input.body.shaderRsrc1 = 0x002c0082u;
    input.body.shaderRsrc2 = 0x00000184u;
    input.game = {direct.data(), compute.data(), 2u, suffix.data(), 96u, SdrTenBitVideoOutFormat, 0u, static_cast<std::uint32_t>(output.size())};
    input.overlayAddress = 0x400000u;
    input.overlayDestination = output.data();

    const Pm4Result body = buildIntegratedGnmPm4Body(input.body);
    assert(body && body.stream.wordCount == 89u);
    const GnmIntegratedOverlayResult accepted = buildIntegratedGnmOverlay(input);
    assert(accepted && accepted.packet.count == 3u && accepted.packet.overlayIndex == 2u && accepted.packet.overlayWordCount == output.size());
    assert(accepted.packet.directAddresses[1] == direct[1].address && accepted.packet.directBytes[1] == 128u);
    assert(accepted.packet.directAddresses[2] == input.overlayAddress && accepted.packet.directBytes[2] == output.size() * 4u);
    for (std::uint32_t index = 0; index < body.stream.wordCount; ++index) assert(output[index] == body.stream.words[index]);
    for (std::uint32_t index = 0; index < 64u; ++index) assert(output[body.stream.wordCount + index] == suffix[32u + index]);
    assert(direct[1].byteCount == 384u && suffix[32] == 0xC03E1000u);

    output.fill(0xDEADBEEFu);
    input.body.submissionPath = GnmSubmissionPath::DecoupledVideoOutFlip;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::BodyRejected && allSentinel(output));
    input.body.submissionPath = GnmSubmissionPath::IntegratedSubmitAndFlip;
    input.body.ticket.sequence = 0u;
    const GnmIntegratedOverlayResult badTicket = buildIntegratedGnmOverlay(input);
    assert(badTicket.error == GnmIntegratedOverlayError::BodyRejected && badTicket.bodyError == Pm4Error::InvalidTicket && allSentinel(output));
    input.body.ticket.sequence = 17u;

    input.overlayAddress = input.body.fenceAddress;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::ResourceOverlap && allSentinel(output));
    input.overlayAddress = 0x400000u;
    direct[0].address = input.body.shaderAddress;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::ResourceOverlap && allSentinel(output));
    direct[0].address = 0x100000u;

    input.game.overlayCapacityWords = static_cast<std::uint32_t>(output.size() - 1u);
    const GnmIntegratedOverlayResult shortCapacity = buildIntegratedGnmOverlay(input);
    assert(shortCapacity.error == GnmIntegratedOverlayError::PlanRejected && shortCapacity.planError == GnmIntegratedError::OverlayCapacity && allSentinel(output));
    input.game.overlayCapacityWords = static_cast<std::uint32_t>(output.size());
    suffix[33] = 0u;
    const GnmIntegratedOverlayResult missingTail = buildIntegratedGnmOverlay(input);
    assert(missingTail.error == GnmIntegratedOverlayError::PlanRejected && missingTail.planError == GnmIntegratedError::MissingTail && allSentinel(output));
    suffix[33] = 0x68750777u;

    input.overlayAddress = direct[1].address;
    const GnmIntegratedOverlayResult overlapsGame = buildIntegratedGnmOverlay(input);
    assert(overlapsGame.error == GnmIntegratedOverlayError::PacketRejected && overlapsGame.packetError == GnmIntegratedPacketError::OverlappingGameBuffer && allSentinel(output));
    input.overlayAddress = 0x400000u;

    std::array<std::uint32_t, 64> tailOnly{};
    placeTail(tailOnly.data(), 0u, 64u);
    direct[1].byteCount = 256u;
    input.game.compute = nullptr;
    input.game.finalDirectSuffix = tailOnly.data();
    input.game.suffixWords = static_cast<std::uint32_t>(tailOnly.size());
    output.fill(0xDEADBEEFu);
    const GnmIntegratedOverlayResult replaced = buildIntegratedGnmOverlay(input);
    assert(replaced && replaced.packet.count == 2u && replaced.packet.overlayIndex == 1u && !replaced.packet.hasComputeArrays);
    for (std::uint32_t index = 0; index < 64u; ++index) assert(output[body.stream.wordCount + index] == tailOnly[index]);

    constexpr std::uint64_t terminalAddress = 0x500000u;
    constexpr std::uint32_t terminalToken = 0x12345678u;
    input.terminalFence = {terminalAddress, terminalToken};
    output.fill(0xDEADBEEFu);
    const GnmIntegratedOverlayResult terminal = buildIntegratedGnmOverlay(input);
    assert(terminal && terminal.packet.overlayWordCount == output.size());
    assert(output[body.stream.wordCount + 1u] == 0x68750781u && output[body.stream.wordCount + 2u] == terminalAddress && output[body.stream.wordCount + 3u] == 0u && output[body.stream.wordCount + 4u] == terminalToken && output[body.stream.wordCount + 5u] == 0x28u);
    assert(tailOnly[1] == 0x68750777u);

    output.fill(0xDEADBEEFu);
    input.terminalFence.address = input.body.shaderAddress;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::ResourceOverlap && allSentinel(output));
    input.terminalFence.address = input.body.destinationAddress;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::ResourceOverlap && allSentinel(output));
    input.terminalFence.address = direct[0].address;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::TerminalRejected && allSentinel(output));
    input.terminalFence.address = input.overlayAddress;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::TerminalRejected && allSentinel(output));
    input.terminalFence.address = terminalAddress;
    tailOnly[1] = 0x68750780u;
    assert(buildIntegratedGnmOverlay(input).error == GnmIntegratedOverlayError::TerminalRejected && allSentinel(output));
    tailOnly[1] = 0x68750777u;
}
