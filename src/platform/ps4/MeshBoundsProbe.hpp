#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/PlayerProbe.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Ps4 {

struct MeshBoundsCandidate {
    std::uint64_t pawn{};
    std::uint64_t mesh{};
    RelativePosition root{};
    RelativePosition origin{};
    RelativePosition extent{};
    double sphereRadius{};
    double originFromRoot{};
};

struct MeshBoundsProbeResult {
    std::vector<MeshBoundsCandidate> candidates;
    std::size_t attempted{};
    std::size_t missingPosition{};
    std::size_t stale{};
    std::size_t unreadable{};
    std::size_t attached{};
    std::size_t worldFlagUnset{};
    std::size_t implausible{};
    std::size_t changed{};
};

std::optional<MeshBoundsProbeResult> probeMeshBounds(ProcessMemory& memory, const PlayerProbeResult& players, std::string& error, std::size_t maximumMeshes = 16);

}
