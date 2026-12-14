#include "platform/ps4/game/PlayerBoxSelection.hpp"

#include <optional>

namespace Winshipping::Ps4::Game {
namespace {

std::optional<std::uint8_t> localTeam(const PlayerProbeResult& players, std::uint64_t localPawn) {
    if (!localPawn || players.arrayDrifted) return std::nullopt;
    std::optional<std::uint8_t> team;
    for (const PlayerProbeEntry& player : players.players) {
        if (player.pawn != localPawn) continue;
        if (team || !player.playerState || !player.root || player.team == 0xFFu) return std::nullopt;
        team = player.team;
    }
    return team;
}

bool knownBot(const PlayerProbeResult& players, std::uint64_t pawn) {
    if (players.arrayDrifted) return false;
    for (const PlayerProbeEntry& player : players.players) if (player.pawn == pawn && player.isBot == true) return true;
    return false;
}

}

std::vector<Unreal::PlayerBox> selectRuntimePlayerBoxes(const PlayerProbeResult& players, const PlayerPreviewResult& preview, std::uint64_t localPawn, bool ignoreTeams, bool includeBots) {
    std::vector<Unreal::PlayerBox> boxes;
    boxes.reserve(preview.boxes.size());
    const auto team = ignoreTeams ? std::nullopt : localTeam(players, localPawn);
    for (const PreviewBox& candidate : preview.boxes) {
        if (localPawn && candidate.box.actor == localPawn) continue;
        if (team && candidate.team != 0xFFu && candidate.team == *team) continue;
        if (!includeBots && knownBot(players, candidate.box.actor)) continue;
        boxes.push_back(candidate.box);
    }
    return boxes;
}

}
