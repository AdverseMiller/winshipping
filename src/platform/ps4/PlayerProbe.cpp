#include "platform/ps4/PlayerProbe.hpp"

#include "Offsets.hpp"
#include "math/Finite.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4 {
namespace {

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};
static_assert(sizeof(RemoteArray) == 16);
constexpr std::size_t PawnRootMeshBytes = Offsets::PlayerPawnMesh - Offsets::ActorRootComponent + sizeof(std::uint64_t);
static_assert(Offsets::PlayerPawnMesh > Offsets::ActorRootComponent && PawnRootMeshBytes <= 4096);

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

bool validPosition(const RelativePosition& position) { return Math::isFinite(position.x) && Math::isFinite(position.y) && Math::isFinite(position.z) && position.x > -1e8 && position.x < 1e8 && position.y > -1e8 && position.y < 1e8 && position.z > -1e8 && position.z < 1e8; }

bool validArray(const RemoteArray& array) { return array.count >= 0 && array.count <= 256 && array.capacity >= array.count && array.capacity <= 4096 && (!array.count || validPointer(array.data)); }

bool readArray(ProcessMemory& memory, std::uint64_t gameState, RemoteArray& array) { return memory.read(gameState + Offsets::GameStatePlayerArray, MutableBytes{reinterpret_cast<std::uint8_t*>(&array), sizeof(array)}) == 0 && validArray(array); }

}

std::optional<PlayerProbeResult> probePlayers(ProcessMemory& memory, const WorldProbe& world, std::string& error, bool readBotFlags) {
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        RemoteArray array{};
        if (!readArray(memory, world.gameState, array)) { error = "PS4 PlayerArray is unreadable or has invalid bounds"; return std::nullopt; }
        PlayerProbeResult result;
        result.rawCount = static_cast<std::size_t>(array.count);
        std::vector<std::uint64_t> states(result.rawCount);
        if (!states.empty() && memory.read(array.data, MutableBytes{reinterpret_cast<std::uint8_t*>(states.data()), states.size() * sizeof(states[0])}) != 0) {
            if (!attempt) continue;
            error = "PS4 PlayerArray entries changed or became unreadable";
            return std::nullopt;
        }
        result.players.reserve(states.size());
        for (const std::uint64_t state : states) {
            if (!validPointer(state)) { ++result.invalidStates; continue; }
            result.players.push_back(PlayerProbeEntry{state, 0, 0, 0, 0, 0, std::nullopt, std::nullopt});
        }
        std::vector<ReadRequest> reads;
        reads.reserve(result.players.size() * (readBotFlags ? 3u : 2u));
        std::vector<std::uint8_t> botFlags(readBotFlags ? result.players.size() : 0u);
        for (std::size_t index = 0; index < result.players.size(); ++index) {
            PlayerProbeEntry& player = result.players[index];
            reads.push_back(ReadRequest{player.playerState + Offsets::PlayerStatePawnPrivate, MutableBytes{reinterpret_cast<std::uint8_t*>(&player.pawn), sizeof(player.pawn)}});
            reads.push_back(ReadRequest{player.playerState + Offsets::PlayerStateTeamIndex, MutableBytes{&player.team, sizeof(player.team)}});
            if (readBotFlags) reads.push_back(ReadRequest{player.playerState + Offsets::PlayerStateBotFlags, MutableBytes{&botFlags[index], sizeof(botFlags[index])}});
        }
        const bool stateBatchReady = reads.empty() || memory.readBatch(MutableReadRequests{reads}) == 0;
        if (!stateBatchReady) {
            for (std::size_t index = 0; index < result.players.size(); ++index) {
                PlayerProbeEntry& player = result.players[index];
                player.pawn = 0;
                player.team = 0;
                const bool stateReadable = memory.read(player.playerState + Offsets::PlayerStatePawnPrivate, MutableBytes{reinterpret_cast<std::uint8_t*>(&player.pawn), sizeof(player.pawn)}) == 0 && memory.read(player.playerState + Offsets::PlayerStateTeamIndex, MutableBytes{&player.team, sizeof(player.team)}) == 0;
                if (!stateReadable) { player.pawn = 0; player.team = 0; ++result.unreadableStates; }
                if (readBotFlags && memory.read(player.playerState + Offsets::PlayerStateBotFlags, MutableBytes{&botFlags[index], sizeof(botFlags[index])}) == 0) player.isBot = (botFlags[index] & Offsets::PlayerStateBotMask) != 0;
            }
        } else if (readBotFlags) {
            for (std::size_t index = 0; index < result.players.size(); ++index) result.players[index].isBot = (botFlags[index] & Offsets::PlayerStateBotMask) != 0;
        }
        reads.clear();
        std::vector<std::size_t> pawnIndexes;
        std::vector<std::array<std::uint8_t, PawnRootMeshBytes>> pawnRootMesh(result.players.size());
        for (std::size_t index = 0; index < result.players.size(); ++index) {
            PlayerProbeEntry& player = result.players[index];
            if (!player.pawn) continue;
            if (!validPointer(player.pawn)) { ++result.invalidPawns; player.pawn = 0; continue; }
            pawnIndexes.push_back(index);
            reads.push_back(ReadRequest{player.pawn + Offsets::ActorRootComponent, MutableBytes{pawnRootMesh[index]}});
            reads.push_back(ReadRequest{player.pawn + Offsets::PlayerPawnDbnoFlags, MutableBytes{&player.dbnoFlags, sizeof(player.dbnoFlags)}});
        }
        const bool pawnBatchReady = reads.empty() || memory.readBatch(MutableReadRequests{reads}) == 0;
        if (pawnBatchReady) {
            for (const std::size_t index : pawnIndexes) {
                PlayerProbeEntry& player = result.players[index];
                std::memcpy(&player.root, pawnRootMesh[index].data(), sizeof(player.root));
                std::memcpy(&player.mesh, pawnRootMesh[index].data() + Offsets::PlayerPawnMesh - Offsets::ActorRootComponent, sizeof(player.mesh));
            }
        } else {
            for (const std::size_t index : pawnIndexes) {
                PlayerProbeEntry& player = result.players[index];
                player.root = 0;
                player.mesh = 0;
                player.dbnoFlags = 0;
                if (memory.read(player.pawn + Offsets::ActorRootComponent, MutableBytes{reinterpret_cast<std::uint8_t*>(&player.root), sizeof(player.root)}) == 0 && memory.read(player.pawn + Offsets::PlayerPawnMesh, MutableBytes{reinterpret_cast<std::uint8_t*>(&player.mesh), sizeof(player.mesh)}) == 0 && memory.read(player.pawn + Offsets::PlayerPawnDbnoFlags, MutableBytes{&player.dbnoFlags, sizeof(player.dbnoFlags)}) == 0) continue;
                player.pawn = 0;
                player.root = 0;
                player.mesh = 0;
                player.dbnoFlags = 0;
                ++result.unreadablePawns;
            }
        }
        reads.clear();
        std::vector<RelativePosition> positions(result.players.size());
        std::vector<std::size_t> rootIndexes;
        for (std::size_t index = 0; index < result.players.size(); ++index) {
            PlayerProbeEntry& player = result.players[index];
            if (!player.pawn) continue;
            ++result.resolvedPawns;
            if (!player.root) continue;
            if (!validPointer(player.root)) { player.root = 0; ++result.unreadableRoots; continue; }
            rootIndexes.push_back(index);
            reads.push_back(ReadRequest{player.root + Offsets::SceneComponentRelativeLocation, MutableBytes{reinterpret_cast<std::uint8_t*>(&positions[index]), sizeof(positions[index])}});
        }
        if (!reads.empty() && memory.readBatch(MutableReadRequests{reads}) != 0) {
            for (const std::size_t index : rootIndexes) {
                if (memory.read(result.players[index].root + Offsets::SceneComponentRelativeLocation, MutableBytes{reinterpret_cast<std::uint8_t*>(&positions[index]), sizeof(positions[index])}) == 0) continue;
                result.players[index].root = 0;
                ++result.unreadableRoots;
            }
        }
        for (const std::size_t index : rootIndexes) if (result.players[index].root && validPosition(positions[index])) result.players[index].relativePosition = positions[index];
        RemoteArray finalArray{};
        if (!readArray(memory, world.gameState, finalArray)) { error = "PS4 PlayerArray changed or became unreadable after probe"; return std::nullopt; }
        if (finalArray.data != array.data) {
            if (!attempt) continue;
            error = "PS4 PlayerArray storage changed twice during probe";
            return std::nullopt;
        }
        if (!attempt && (array.count != world.playerStates || finalArray.count != array.count || finalArray.capacity != array.capacity)) continue;
        result.finalCount = static_cast<std::size_t>(finalArray.count);
        result.arrayDrifted = array.count != world.playerStates || finalArray.count != array.count || finalArray.capacity != array.capacity;
        return result;
    }
    error = "PS4 PlayerArray remained unstable during probe";
    return std::nullopt;
}

}
