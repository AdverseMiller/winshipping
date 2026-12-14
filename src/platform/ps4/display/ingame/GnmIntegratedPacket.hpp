#pragma once

#include "platform/ps4/display/ingame/GnmIntegratedPlan.hpp"

#include <array>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct GnmIntegratedPacketInput {
    GnmIntegratedInput metadata{};
    const std::uint32_t* overlayBody{};
    std::uint64_t overlayAddress{};
    std::uint32_t* overlayDestination{};
};

struct GnmIntegratedPacket {
    std::array<std::uint64_t, MaximumIntegratedBuffers> directAddresses{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> directBytes{};
    std::array<std::uint64_t, MaximumIntegratedBuffers> computeAddresses{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> computeBytes{};
    std::uint32_t count{};
    std::uint32_t overlayIndex{};
    std::uint32_t overlayWordCount{};
    bool hasComputeArrays{};
};

enum class GnmIntegratedPacketError { None, InvalidInput, PlanRejected, InvalidOverlayAddress, OverlappingGameBuffer, OverlayContainsTail };

struct GnmIntegratedPacketResult {
    GnmIntegratedPacket packet{};
    GnmIntegratedPacketError error{GnmIntegratedPacketError::InvalidInput};
    GnmIntegratedError planError{GnmIntegratedError::None};
    explicit operator bool() const { return error == GnmIntegratedPacketError::None; }
};

// Materializes copied argument arrays and overlay DCB bytes. The caller owns GPU-visible storage,
// preserves the original game's command memory, and must establish frame synchronization separately.
GnmIntegratedPacketResult materializeIntegratedGnmPacket(const GnmIntegratedPacketInput& input);

}
