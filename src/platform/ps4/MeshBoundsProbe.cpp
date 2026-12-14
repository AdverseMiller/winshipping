#include "platform/ps4/MeshBoundsProbe.hpp"

#include "Offsets.hpp"
#include "math/Finite.hpp"

#include <algorithm>
#include <cmath>

namespace Winshipping::Ps4 {
namespace {

struct Bounds {
    RelativePosition origin{};
    RelativePosition extent{};
    double radius{};
};

static_assert(sizeof(Bounds) == 0x38);

bool validPointer(std::uint64_t value) { return value >= 0x10000u && value <= 0x00007FFFFFFFFFFFULL && !(value & 7u); }

template <typename T> bool readValue(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool finitePosition(const RelativePosition& value) { return Math::isFinite(value.x) && Math::isFinite(value.y) && Math::isFinite(value.z) && __builtin_fabs(value.x) < 1e8 && __builtin_fabs(value.y) < 1e8 && __builtin_fabs(value.z) < 1e8; }

double distance(const RelativePosition& left, const RelativePosition& right) { return std::hypot(std::hypot(left.x - right.x, left.y - right.y), left.z - right.z); }

bool plausible(const Bounds& bounds, const RelativePosition& root) {
    if (!finitePosition(bounds.origin) || !finitePosition(root) || !finitePosition(bounds.extent) || !Math::isFinite(bounds.radius)) return false;
    if (bounds.extent.x < 5.0 || bounds.extent.x > 300.0 || bounds.extent.y < 5.0 || bounds.extent.y > 300.0 || bounds.extent.z < 20.0 || bounds.extent.z > 350.0 || bounds.radius < 20.0 || bounds.radius > 600.0) return false;
    if (bounds.radius + 1.0 < std::max({bounds.extent.x, bounds.extent.y, bounds.extent.z})) return false;
    return distance(bounds.origin, root) <= 500.0;
}

bool stable(const Bounds& first, const Bounds& second, const RelativePosition& firstRoot, const RelativePosition& secondRoot) {
    if (!plausible(second, secondRoot) || distance(first.origin, second.origin) > 10.0 || distance(firstRoot, secondRoot) > 10.0) return false;
    if (__builtin_fabs(first.extent.x - second.extent.x) > 5.0 || __builtin_fabs(first.extent.y - second.extent.y) > 5.0 || __builtin_fabs(first.extent.z - second.extent.z) > 5.0 || __builtin_fabs(first.radius - second.radius) > 5.0) return false;
    return true;
}

bool pointersCurrent(ProcessMemory& memory, const PlayerProbeEntry& player) {
    std::uint64_t pawn{};
    std::uint64_t root{};
    std::uint64_t mesh{};
    return readValue(memory, player.playerState + Offsets::PlayerStatePawnPrivate, pawn) && pawn == player.pawn && readValue(memory, player.pawn + Offsets::ActorRootComponent, root) && root == player.root && readValue(memory, player.pawn + Offsets::PlayerPawnMesh, mesh) && mesh == player.mesh;
}

}

std::optional<MeshBoundsProbeResult> probeMeshBounds(ProcessMemory& memory, const PlayerProbeResult& players, std::string& error, std::size_t maximumMeshes) {
    error.clear();
    if (players.arrayDrifted || !maximumMeshes || maximumMeshes > 32u) { error = "PS4 mesh bounds require a stable PlayerArray and a limit of 1..32"; return std::nullopt; }
    MeshBoundsProbeResult result;
    for (const PlayerProbeEntry& player : players.players) {
        if (result.attempted >= maximumMeshes) break;
        if (!validPointer(player.playerState) || !validPointer(player.pawn) || !validPointer(player.root) || !validPointer(player.mesh)) continue;
        ++result.attempted;
        if (!player.relativePosition) { ++result.missingPosition; continue; }
        if (!pointersCurrent(memory, player)) { ++result.stale; continue; }
        std::uint64_t parent{};
        RelativePosition firstRoot{};
        std::uint8_t firstFlags{};
        Bounds first{};
        if (!readValue(memory, player.root + Offsets::SceneComponentAttachParent, parent) || !readValue(memory, player.root + Offsets::SceneComponentRelativeLocation, firstRoot) || !readValue(memory, player.mesh + Offsets::SkinnedMeshBoundsFlags, firstFlags) || !readValue(memory, player.mesh + Offsets::SkinnedMeshCachedWorldOrLocalBounds, first)) { ++result.unreadable; continue; }
        if (parent) { ++result.attached; continue; }
        if (!(firstFlags & Offsets::SkinnedMeshWorldBoundsValidMask)) { ++result.worldFlagUnset; continue; }
        if (!plausible(first, firstRoot)) { ++result.implausible; continue; }
        std::uint8_t secondFlags{};
        RelativePosition secondRoot{};
        Bounds second{};
        if (!readValue(memory, player.mesh + Offsets::SkinnedMeshBoundsFlags, secondFlags) || !readValue(memory, player.mesh + Offsets::SkinnedMeshCachedWorldOrLocalBounds, second) || !readValue(memory, player.root + Offsets::SceneComponentRelativeLocation, secondRoot)) { ++result.unreadable; continue; }
        if (!(secondFlags & Offsets::SkinnedMeshWorldBoundsValidMask) || secondFlags != firstFlags || !stable(first, second, firstRoot, secondRoot)) { ++result.changed; continue; }
        if (!pointersCurrent(memory, player)) { ++result.stale; continue; }
        result.candidates.push_back(MeshBoundsCandidate{player.pawn, player.mesh, secondRoot, second.origin, second.extent, second.radius, distance(second.origin, secondRoot)});
    }
    return result;
}

}
