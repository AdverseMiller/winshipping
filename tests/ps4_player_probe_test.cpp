#include "Offsets.hpp"
#include "platform/ps4/PlayerProbe.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_map>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    std::size_t reads{};
    std::size_t rootMeshReads{};

    int read(std::uint64_t address, MutableBytes output) override {
        ++reads;
        if (output.size() == Offsets::PlayerPawnMesh - Offsets::ActorRootComponent + sizeof(std::uint64_t)) ++rootMeshReads;
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto byte = bytes_.find(address + index);
            if (byte == bytes_.end()) return -1;
            output.data()[index] = byte->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes_[address + index] = source[index];
    }

    void fill(std::uint64_t address, std::size_t length) {
        for (std::size_t index = 0; index < length; ++index) bytes_[address + index] = 0;
    }

  private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
};

struct RemoteArray {
    std::uint64_t data;
    std::int32_t count;
    std::int32_t capacity;
};

}

int main() {
    constexpr std::uint64_t state1 = 0x10060000;
    constexpr std::uint64_t state2 = 0x10070000;
    constexpr std::uint64_t state3 = 0x100B0000;
    constexpr std::uint64_t pawn = 0x10080000;
    constexpr std::uint64_t unreadablePawn = 0x100C0000;
    constexpr std::uint64_t root = 0x10090000;
    constexpr std::uint64_t mesh = 0x100A0000;
    const Winshipping::Ps4::WorldProbe world{0x10010000, 0x10020000, 0x10030000, 0x10040000, 2};
    FixtureMemory memory;
    memory.put(world.gameState + Offsets::GameStatePlayerArray, RemoteArray{0x10050000, 2, 4});
    memory.put(0x10050000, state1);
    memory.put(0x10050008, state2);
    memory.put(state1 + Offsets::PlayerStatePawnPrivate, pawn);
    memory.put(state1 + Offsets::PlayerStateTeamIndex, std::uint8_t{7});
    memory.put(state2 + Offsets::PlayerStatePawnPrivate, std::uint64_t{0});
    memory.put(state2 + Offsets::PlayerStateTeamIndex, std::uint8_t{9});
    memory.fill(pawn + Offsets::ActorRootComponent, Offsets::PlayerPawnMesh - Offsets::ActorRootComponent + sizeof(std::uint64_t));
    memory.put(pawn + Offsets::ActorRootComponent, root);
    memory.put(pawn + Offsets::PlayerPawnMesh, mesh);
    memory.put(pawn + Offsets::PlayerPawnDbnoFlags, Offsets::PlayerPawnDbnoMask);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Ps4::RelativePosition{10.0, 20.0, 30.0});
    std::string error;
    const auto result = Winshipping::Ps4::probePlayers(memory, world, error);
    assert(memory.rootMeshReads == 1 && memory.reads == 10);
    assert(result && result->rawCount == 2 && result->resolvedPawns == 1 && result->players.size() == 2);
    assert(result->players[0].playerState == state1 && result->players[0].pawn == pawn && result->players[0].root == root && result->players[0].mesh == mesh);
    assert(result->players[0].team == 7 && (result->players[0].dbnoFlags & Offsets::PlayerPawnDbnoMask) && result->players[0].relativePosition && result->players[0].relativePosition->z == 30.0);
    assert(result->players[1].playerState == state2 && result->players[1].pawn == 0 && !result->players[1].relativePosition);
    assert(!result->players[0].isBot && !result->players[1].isBot);
    memory.put(state1 + Offsets::PlayerStateBotFlags, Offsets::PlayerStateBotMask);
    memory.put(state2 + Offsets::PlayerStateBotFlags, std::uint8_t{0});
    const auto classified = Winshipping::Ps4::probePlayers(memory, world, error, true);
    assert(classified && classified->players[0].isBot == true && classified->players[1].isBot == false);
    memory.put(root + Offsets::SceneComponentRelativeLocation, std::uint64_t{0x7ff8000000000000ULL});
    error.clear();
    const auto invalidPosition = Winshipping::Ps4::probePlayers(memory, world, error);
    assert(invalidPosition && !invalidPosition->players[0].relativePosition);
    memory.put(world.gameState + Offsets::GameStatePlayerArray, RemoteArray{0x10050000, 3, 4});
    memory.put(0x10050010, state3);
    memory.put(state3 + Offsets::PlayerStatePawnPrivate, unreadablePawn);
    memory.put(state3 + Offsets::PlayerStateTeamIndex, std::uint8_t{5});
    memory.put(unreadablePawn + Offsets::ActorRootComponent, root);
    memory.put(unreadablePawn + Offsets::PlayerPawnMesh, mesh);
    error.clear();
    const auto partial = Winshipping::Ps4::probePlayers(memory, world, error, true);
    assert(partial && partial->rawCount == 3 && partial->finalCount == 3 && partial->arrayDrifted);
    assert(partial->resolvedPawns == 1 && partial->unreadablePawns == 1 && partial->players.size() == 3 && partial->players[2].pawn == 0);
    assert(partial->players[0].isBot == true && partial->players[1].isBot == false && !partial->players[2].isBot);
    memory.put(world.gameState + Offsets::GameStatePlayerArray, RemoteArray{0x10050000, 300, 400});
    error.clear();
    assert(!Winshipping::Ps4::probePlayers(memory, world, error) && error.find("invalid bounds") != std::string::npos);
    std::cout << "PS4 player probe tests passed\n";
}
