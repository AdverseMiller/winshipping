#include "Offsets.hpp"
#include "platform/ps4/PlayerContextProbe.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_map>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto found = bytes.find(address + index);
            if (found == bytes.end()) return -1;
            output.data()[index] = found->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes[address + index] = source[index];
    }

    std::unordered_map<std::uint64_t, std::uint8_t> bytes;
};

}

int main() {
    constexpr std::uint64_t controller = 0x10010000;
    constexpr std::uint64_t state = 0x10020000;
    constexpr std::uint64_t pawn = 0x10030000;
    constexpr std::uint64_t mesh = 0x10040000;
    FixtureMemory memory;
    memory.put(controller + Offsets::ControllerPlayerState, state);
    memory.put(state + Offsets::PlayerStateTeamIndex, std::uint8_t{5});
    memory.put(state + Offsets::PlayerStatePawnPrivate, pawn);
    memory.put(pawn + Offsets::PlayerPawnMesh, mesh);
    memory.put(mesh + Offsets::SkinnedMeshRenderFlags, std::uint8_t{Offsets::SkinnedMeshRecentlyRenderedMask | Offsets::SkinnedMeshUseScreenRenderStateMask});
    Winshipping::Ps4::CameraSnapshot camera{};
    camera.localController = controller;
    camera.localPawn = pawn;
    Winshipping::Ps4::PlayerProbeResult players;
    players.players.push_back(Winshipping::Ps4::PlayerProbeEntry{state, pawn, 0, mesh, 5, 0, std::nullopt});
    std::string error;
    const auto good = Winshipping::Ps4::probePlayerContext(memory, camera, players, error);
    assert(good && good->localTeam && good->localTeam->team == 5 && good->localTeam->inPlayerArray && good->localTeam->arrayTeamMatches && good->localTeam->pawnMatches == true);
    assert(good->meshes.size() == 1 && good->meshes[0].flags == 0x22 && good->meshes[0].recentlyRendered && good->meshes[0].usesScreenRenderState);

    players.players[0].team = 9;
    const auto mismatch = Winshipping::Ps4::probePlayerContext(memory, camera, players, error);
    assert(mismatch && mismatch->localTeam && !mismatch->localTeam->arrayTeamMatches);
    players.players[0].team = 5;

    memory.put(state + Offsets::PlayerStatePawnPrivate, std::uint64_t{0x10060000});
    const auto stalePawn = Winshipping::Ps4::probePlayerContext(memory, camera, players, error);
    assert(stalePawn && stalePawn->localTeam && stalePawn->localTeam->pawnMatches == false && stalePawn->meshes.empty() && stalePawn->staleMeshes == 1);
    memory.put(state + Offsets::PlayerStatePawnPrivate, pawn);

    memory.put(pawn + Offsets::PlayerPawnMesh, std::uint64_t{0x10050000});
    const auto stale = Winshipping::Ps4::probePlayerContext(memory, camera, players, error);
    assert(stale && stale->meshes.empty() && stale->staleMeshes == 1);
    memory.put(pawn + Offsets::PlayerPawnMesh, mesh);

    memory.bytes.erase(mesh + Offsets::SkinnedMeshRenderFlags);
    const auto unreadable = Winshipping::Ps4::probePlayerContext(memory, camera, players, error);
    assert(unreadable && unreadable->meshes.empty() && unreadable->unreadableMeshes == 1);
    memory.put(mesh + Offsets::SkinnedMeshRenderFlags, std::uint8_t{0});

    memory.put(controller + Offsets::ControllerPlayerState, std::uint64_t{0});
    const auto noLocalState = Winshipping::Ps4::probePlayerContext(memory, camera, players, error);
    assert(noLocalState && !noLocalState->localTeam && noLocalState->meshes.size() == 1 && !noLocalState->meshes[0].recentlyRendered);
    memory.put(controller + Offsets::ControllerPlayerState, state);

    assert(!Winshipping::Ps4::probePlayerContext(memory, camera, players, error, 0));
    std::cout << "PS4 player context probe tests passed\n";
}
