#include "platform/ps4/game/PlayerBoxSelection.hpp"

#include <cassert>
#include <cstdint>

using Winshipping::Ps4::PlayerProbeEntry;
using Winshipping::Ps4::PlayerProbeResult;
using Winshipping::Ps4::PlayerPreviewResult;
using Winshipping::Ps4::PreviewBox;
using Winshipping::Ps4::Game::selectRuntimePlayerBoxes;

namespace {

constexpr std::uint64_t LocalPawn = 0x10000;
constexpr std::uint64_t AlliedPawn = 0x20000;
constexpr std::uint64_t EnemyPawn = 0x30000;

PlayerProbeEntry player(std::uint64_t state, std::uint64_t pawn, std::uint8_t team) { return {state, pawn, pawn + 0x1000, 0, team, 0, std::nullopt}; }

PreviewBox preview(std::uint64_t actor, std::uint8_t team) { return {Unreal::PlayerBox{actor, 10, 20, 30, 40, false, false}, team, 100.0, 90.0, 30.0}; }

}

int main() {
    PlayerProbeResult players;
    players.players = {player(0x40000, LocalPawn, 2), player(0x50000, AlliedPawn, 2), player(0x60000, EnemyPawn, 3)};
    PlayerPreviewResult projected;
    projected.boxes = {preview(LocalPawn, 2), preview(AlliedPawn, 2), preview(EnemyPawn, 3)};
    const auto enemiesOnly = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true);
    assert(enemiesOnly.size() == 1 && enemiesOnly.front().actor == EnemyPawn);
    const auto allOthers = selectRuntimePlayerBoxes(players, projected, LocalPawn, true, true);
    assert(allOthers.size() == 2 && allOthers[0].actor == AlliedPawn && allOthers[1].actor == EnemyPawn);

    players.players[2].isBot = true;
    assert(selectRuntimePlayerBoxes(players, projected, LocalPawn, false, false).empty());
    const auto botExcludedWithTeamsIgnored = selectRuntimePlayerBoxes(players, projected, LocalPawn, true, false);
    assert(botExcludedWithTeamsIgnored.size() == 1 && botExcludedWithTeamsIgnored[0].actor == AlliedPawn);
    assert(selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true).size() == 1);
    players.players[2].isBot = std::nullopt;
    projected.boxes[2].box.downed = true;
    const auto unknownBot = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, false);
    assert(unknownBot.size() == 1 && unknownBot[0].actor == EnemyPawn && unknownBot[0].downed);
    players.players[2].isBot = false;
    assert(selectRuntimePlayerBoxes(players, projected, LocalPawn, false, false).size() == 1);

    players.players.front().team = 0;
    projected.boxes[1].team = 0;
    const auto zeroTeam = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true);
    assert(zeroTeam.size() == 1 && zeroTeam.front().actor == EnemyPawn);

    projected.boxes[1].team = 0xFFu;
    const auto unknownAllyTeam = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true);
    assert(unknownAllyTeam.size() == 2);
    players.players.front().team = 0xFFu;
    const auto unknownLocalTeam = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true);
    assert(unknownLocalTeam.size() == 2);
    players.players.front().team = 0;
    projected.boxes[1].team = 0;

    players.players.front().pawn = 0;
    const auto missingLocal = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true);
    assert(missingLocal.size() == 2);
    players.players.front().pawn = LocalPawn;
    players.arrayDrifted = true;
    const auto drifted = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true);
    assert(drifted.size() == 2);
    players.players[2].isBot = true;
    assert(selectRuntimePlayerBoxes(players, projected, LocalPawn, false, false).size() == 2);
    players.arrayDrifted = false;
    players.players.push_back(player(0x70000, LocalPawn, 0));
    const auto duplicateLocal = selectRuntimePlayerBoxes(players, projected, LocalPawn, false, true);
    assert(duplicateLocal.size() == 2);
}
