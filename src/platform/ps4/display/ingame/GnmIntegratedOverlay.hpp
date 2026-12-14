#pragma once

#include "platform/ps4/display/ingame/GnmIntegratedPacket.hpp"
#include "platform/ps4/display/ingame/GnmPm4.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct GnmTerminalFenceRequest { std::uint64_t address{}; std::uint32_t token{}; };

struct GnmIntegratedOverlayInput {
    GnmPm4Input body{};
    GnmIntegratedInput game{};
    std::uint64_t overlayAddress{};
    std::uint32_t* overlayDestination{};
    GnmTerminalFenceRequest terminalFence{};
};

enum class GnmIntegratedOverlayError { None, InvalidInput, BodyRejected, PlanRejected, InvalidOverlayAddress, ResourceOverlap, PacketRejected, TerminalRejected };

struct GnmIntegratedOverlayResult {
    GnmIntegratedPacket packet{};
    GnmIntegratedOverlayError error{GnmIntegratedOverlayError::InvalidInput};
    Pm4Error bodyError{Pm4Error::None};
    GnmIntegratedError planError{GnmIntegratedError::None};
    GnmIntegratedPacketError packetError{GnmIntegratedPacketError::None};
    explicit operator bool() const { return error == GnmIntegratedOverlayError::None; }
};

// game.direct, game.compute, and game.finalDirectSuffix must point to stable, readable caller-owned copies; this builder cannot probe process mappings.
// Produces an offline candidate DCB body, moves a copied prepareFlip tail behind it, and builds replacement argument arrays. An optional terminal request rewrites only that private copied tail. No GPU allocation, upload, hook, or submit occurs.
GnmIntegratedOverlayResult buildIntegratedGnmOverlay(const GnmIntegratedOverlayInput& input);

}
