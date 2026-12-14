#include "platform/ps4/display/ingame/GnmIntegratedOverlay.hpp"
#include "platform/ps4/display/ingame/GnmTerminalPacketMaterialization.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t GpuAddressLimit = 1ull << 48;
constexpr std::uint32_t MaximumSuffixWords = 128;

struct Range { std::uint64_t address{}; std::uint64_t bytes{}; };

GnmIntegratedOverlayResult fail(GnmIntegratedOverlayError error, Pm4Error bodyError = Pm4Error::None, GnmIntegratedError planError = GnmIntegratedError::None, GnmIntegratedPacketError packetError = GnmIntegratedPacketError::None) { return {{}, error, bodyError, planError, packetError}; }

bool overlaps(const Range& first, const Range& second) { return first.bytes && second.bytes && first.address < second.address + second.bytes && second.address < first.address + first.bytes; }

bool overlapsResources(const Range& range, const std::array<Range, 4>& resources) {
    for (const Range& resource : resources) {
        if (overlaps(range, resource)) return true;
    }
    return false;
}

}

GnmIntegratedOverlayResult buildIntegratedGnmOverlay(const GnmIntegratedOverlayInput& input) {
    if (!input.game.direct || !input.game.finalDirectSuffix || !input.game.count || input.game.count > MaximumIntegratedBuffers || input.game.suffixWords < 64u || input.game.suffixWords > MaximumSuffixWords || input.game.overlayWords || !input.overlayDestination || (reinterpret_cast<std::uintptr_t>(input.game.finalDirectSuffix) & 3u) || (reinterpret_cast<std::uintptr_t>(input.overlayDestination) & 3u)) return fail(GnmIntegratedOverlayError::InvalidInput);

    std::array<GnmCommandView, MaximumIntegratedBuffers> direct{};
    std::array<GnmCommandView, MaximumIntegratedBuffers> compute{};
    std::array<std::uint32_t, MaximumSuffixWords> suffix{};
    std::memcpy(direct.data(), input.game.direct, static_cast<std::size_t>(input.game.count) * sizeof(GnmCommandView));
    if (input.game.compute) std::memcpy(compute.data(), input.game.compute, static_cast<std::size_t>(input.game.count) * sizeof(GnmCommandView));
    std::memcpy(suffix.data(), input.game.finalDirectSuffix, static_cast<std::size_t>(input.game.suffixWords) * sizeof(std::uint32_t));

    GnmIntegratedInput game = input.game;
    game.direct = direct.data();
    game.compute = input.game.compute ? compute.data() : nullptr;
    game.finalDirectSuffix = suffix.data();
    const bool terminalRequested = input.terminalFence.address || input.terminalFence.token;

    const Pm4Result body = buildIntegratedGnmPm4Body(input.body);
    if (!body) return fail(GnmIntegratedOverlayError::BodyRejected, body.error);
    game.overlayWords = body.stream.wordCount;
    const GnmIntegratedResult planned = planIntegratedGnmSubmit(game);
    if (!planned) return fail(GnmIntegratedOverlayError::PlanRejected, Pm4Error::None, planned.error);

    const std::uint64_t overlayBytes = static_cast<std::uint64_t>(planned.plan.overlayTotalWords) * sizeof(std::uint32_t);
    if (!input.overlayAddress || (input.overlayAddress & 255u) || input.overlayAddress >= GpuAddressLimit || overlayBytes > GpuAddressLimit - input.overlayAddress) return fail(GnmIntegratedOverlayError::InvalidOverlayAddress);

    const std::array<Range, 4> resources{{{input.body.destinationAddress, input.body.destinationBytes}, {input.body.shaderAddress, input.body.shaderBytes}, {input.body.tableAddress, input.body.tableBytes}, {input.body.fenceAddress, input.body.fenceBytes}}};
    if (overlapsResources({input.overlayAddress, overlayBytes}, resources)) return fail(GnmIntegratedOverlayError::ResourceOverlap);
    if (terminalRequested && overlapsResources({input.terminalFence.address, sizeof(std::uint32_t)}, resources)) return fail(GnmIntegratedOverlayError::ResourceOverlap);
    for (std::uint32_t index = 0; index < game.count; ++index) {
        if (overlapsResources({direct[index].address, direct[index].byteCount}, resources)) return fail(GnmIntegratedOverlayError::ResourceOverlap);
        if (game.compute && overlapsResources({compute[index].address, compute[index].byteCount}, resources)) return fail(GnmIntegratedOverlayError::ResourceOverlap);
    }

    GnmIntegratedPacketResult packet{};
    if (terminalRequested) {
        const GnmTerminalPacketResult terminal = materializeGnmPacketWithTerminalFence({game, body.stream.words, input.overlayAddress, input.overlayDestination}, input.terminalFence.address, input.terminalFence.token);
        if (!terminal) return fail(GnmIntegratedOverlayError::TerminalRejected, Pm4Error::None, terminal.materialized.planError, terminal.materialized.error);
        packet = terminal.materialized;
    } else packet = materializeIntegratedGnmPacket({game, body.stream.words, input.overlayAddress, input.overlayDestination});
    if (!packet) return fail(GnmIntegratedOverlayError::PacketRejected, Pm4Error::None, packet.planError, packet.error);
    return {packet.packet, GnmIntegratedOverlayError::None, Pm4Error::None, GnmIntegratedError::None, GnmIntegratedPacketError::None};
}

}
