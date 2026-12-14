#include "platform/ps4/PlayerContextProbe.hpp"

#include "Offsets.hpp"

#include <algorithm>

namespace Winshipping::Ps4 {
namespace {

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

template <typename T> bool readValue(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

}

std::optional<PlayerContextEvidence> probePlayerContext(ProcessMemory& memory, const CameraSnapshot& camera, const PlayerProbeResult& players, std::string& error, std::size_t maximumMeshes) {
    if (!validPointer(camera.localController) || maximumMeshes == 0 || maximumMeshes > 32) { error = "PS4 player context has invalid controller or mesh limit"; return std::nullopt; }
    PlayerContextEvidence result;
    std::uint64_t localState{};
    if (!readValue(memory, camera.localController + Offsets::ControllerPlayerState, localState)) { error = "PS4 local controller PlayerState is unreadable"; return std::nullopt; }
    if (validPointer(localState)) {
        LocalTeamEvidence local{};
        local.playerState = localState;
        if (!readValue(memory, localState + Offsets::PlayerStateTeamIndex, local.team)) { error = "PS4 local PlayerState team is unreadable"; return std::nullopt; }
        const auto matching = std::find_if(players.players.begin(), players.players.end(), [localState](const PlayerProbeEntry& player) { return player.playerState == localState; });
        local.inPlayerArray = matching != players.players.end();
        local.arrayTeamMatches = local.inPlayerArray && matching->team == local.team;
        if (camera.localPawn) {
            std::uint64_t statePawn{};
            if (!readValue(memory, localState + Offsets::PlayerStatePawnPrivate, statePawn)) { error = "PS4 local PlayerState pawn is unreadable"; return std::nullopt; }
            local.pawnMatches = statePawn == camera.localPawn;
        }
        result.localTeam = local;
    } else if (localState) { error = "PS4 local controller PlayerState pointer is invalid"; return std::nullopt; }
    for (const PlayerProbeEntry& player : players.players) {
        if (result.meshAttempts >= maximumMeshes) break;
        if (!validPointer(player.pawn) || !validPointer(player.mesh)) continue;
        ++result.meshAttempts;
        std::uint64_t currentPawn{};
        if (!readValue(memory, player.playerState + Offsets::PlayerStatePawnPrivate, currentPawn)) { ++result.unreadableMeshes; continue; }
        if (currentPawn != player.pawn) { ++result.staleMeshes; continue; }
        std::uint64_t currentMesh{};
        if (!readValue(memory, player.pawn + Offsets::PlayerPawnMesh, currentMesh)) { ++result.unreadableMeshes; continue; }
        if (currentMesh != player.mesh) { ++result.staleMeshes; continue; }
        std::uint8_t flags{};
        if (!readValue(memory, player.mesh + Offsets::SkinnedMeshRenderFlags, flags)) { ++result.unreadableMeshes; continue; }
        std::uint64_t confirmedMesh{};
        if (!readValue(memory, player.pawn + Offsets::PlayerPawnMesh, confirmedMesh) || !readValue(memory, player.playerState + Offsets::PlayerStatePawnPrivate, currentPawn)) { ++result.unreadableMeshes; continue; }
        if (confirmedMesh != player.mesh || currentPawn != player.pawn) { ++result.staleMeshes; continue; }
        result.meshes.push_back(MeshRenderEvidence{player.playerState, player.pawn, player.mesh, flags, (flags & Offsets::SkinnedMeshRecentlyRenderedMask) != 0, (flags & Offsets::SkinnedMeshUseScreenRenderStateMask) != 0});
    }
    std::uint64_t confirmedState{};
    if (!readValue(memory, camera.localController + Offsets::ControllerPlayerState, confirmedState) || confirmedState != localState) { error = "PS4 local controller PlayerState changed during context probe"; return std::nullopt; }
    return result;
}

}
