#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/PlayerProbe.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Ps4 {

struct LocalTeamEvidence {
    std::uint64_t playerState{};
    std::uint8_t team{};
    bool inPlayerArray{};
    bool arrayTeamMatches{};
    std::optional<bool> pawnMatches;
};

struct MeshRenderEvidence {
    std::uint64_t playerState{};
    std::uint64_t pawn{};
    std::uint64_t mesh{};
    std::uint8_t flags{};
    bool recentlyRendered{};
    bool usesScreenRenderState{};
};

struct PlayerContextEvidence {
    std::optional<LocalTeamEvidence> localTeam;
    std::vector<MeshRenderEvidence> meshes;
    std::size_t meshAttempts{};
    std::size_t staleMeshes{};
    std::size_t unreadableMeshes{};
};

std::optional<PlayerContextEvidence> probePlayerContext(ProcessMemory& memory, const CameraSnapshot& camera, const PlayerProbeResult& players, std::string& error, std::size_t maximumMeshes = 16);

}
