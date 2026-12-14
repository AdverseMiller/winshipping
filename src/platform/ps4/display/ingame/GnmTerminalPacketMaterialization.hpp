#pragma once

#include "platform/ps4/display/ingame/GnmIntegratedPacket.hpp"
#include "platform/ps4/display/ingame/GnmTerminalFenceTail.hpp"


namespace Winshipping::Ps4::Ingame {

enum class GnmTerminalPacketError { None, InvalidInput, FenceOverlapsCommand, TailRejected, PacketRejected };

struct GnmTerminalPacketResult {
    GnmIntegratedPacketResult materialized{};
    GnmTerminalFenceTailError tailError{GnmTerminalFenceTailError::InvalidInput};
    GnmTerminalPacketError error{GnmTerminalPacketError::InvalidInput};
    std::uint64_t fenceAddress{};
    std::uint32_t token{};
    explicit operator bool() const { return error == GnmTerminalPacketError::None; }
};

// Opt-in offline materialization. The original suffix and game DCB are untouched.
// A successful result identifies the candidate fence written into the copied
// overlay tail; it does not authorize native submission or lease retirement.
// The caller must supply a dedicated, disjoint Direct Onion allocation for the
// fence and separately prove it does not overlap the other four overlay leases.
// Activation also requires a live 0x77 tail capture from the exact game build
// and confirmation against the saved GNM driver; fixtures use synthetic tails.
GnmTerminalPacketResult materializeGnmPacketWithTerminalFence(const GnmIntegratedPacketInput& input, std::uint64_t fenceAddress, std::uint32_t token);

}
