#include "platform/ps4/agent/PlayerAvoidance.hpp"

#include "platform/ps4/Offsets.hpp"

#include <cmath>

namespace Winshipping::Ps4::Agent {
namespace {

struct RemoteArray { std::uint64_t data{}; std::int32_t count{}; std::int32_t capacity{}; };

static_assert(sizeof(RemoteArray) == 16);

bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }
bool position(const Overlay::Vector3& value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) && __builtin_fabs(value.x) < 1e8 && __builtin_fabs(value.y) < 1e8 && __builtin_fabs(value.z) < 1e8; }

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool actorLocation(ProcessMemory& memory, std::uint64_t actor, Overlay::Vector3& location) {
    std::uint64_t root{};
    std::uint64_t parent{};
    if (!read(memory, actor + Offsets::ActorRootComponent, root) || !pointer(root) || !read(memory, root + Offsets::SceneComponentAttachParent, parent)) return false;
    if (parent) {
        std::uint64_t grandparent{};
        if (!pointer(parent) || !read(memory, parent + Offsets::SceneComponentAttachParent, grandparent) || grandparent) return false;
        root = parent;
    }
    return read(memory, root + Offsets::SceneComponentRelativeLocation, location) && position(location);
}

}

std::optional<std::vector<Overlay::Vector3>> otherPlayerPositions(ProcessMemory& memory, const WorldProbe& world, std::uint64_t localPawn) {
    if (!pointer(world.gameState) || !pointer(localPawn)) return std::nullopt;
    RemoteArray array{};
    if (!read(memory, world.gameState + Offsets::GameStatePlayerArray, array) || array.count < 0 || array.count > 256 || array.capacity < array.count || array.capacity > 512 || (array.count && !pointer(array.data))) return std::nullopt;
    std::vector<std::uint64_t> states(static_cast<std::size_t>(array.count));
    if (!states.empty() && memory.read(array.data, MutableBytes{reinterpret_cast<std::uint8_t*>(states.data()), states.size() * sizeof(states[0])}) != 0) return std::nullopt;
    std::vector<Overlay::Vector3> positions;
    positions.reserve(states.size());
    for (const std::uint64_t state : states) {
        if (!state) continue;
        if (!pointer(state)) return std::nullopt;
        std::uint64_t pawn{};
        if (!read(memory, state + Offsets::PlayerStatePawnPrivate, pawn)) return std::nullopt;
        if (!pawn || pawn == localPawn) continue;
        if (!pointer(pawn)) return std::nullopt;
        Overlay::Vector3 location{};
        if (!actorLocation(memory, pawn, location)) return std::nullopt;
        positions.push_back(location);
    }
    RemoteArray confirmed{};
    if (!read(memory, world.gameState + Offsets::GameStatePlayerArray, confirmed) || confirmed.data != array.data || confirmed.count != array.count || confirmed.capacity != array.capacity) return std::nullopt;
    return positions;
}

bool playerNearChest(const std::vector<Overlay::Vector3>& players, const Overlay::Vector3& chest, double distanceMeters) {
    if (!position(chest) || !std::isfinite(distanceMeters) || distanceMeters < 0.0 || distanceMeters > 200.0) return true;
    const double threshold = distanceMeters * 100.0;
    const double maximum = threshold * threshold;
    for (const auto& player : players) {
        if (!position(player)) return true;
        const double dx = player.x - chest.x;
        const double dy = player.y - chest.y;
        const double dz = player.z - chest.z;
        if (dx * dx + dy * dy + dz * dz <= maximum) return true;
    }
    return false;
}

}
