#include "platform/ps4/display/shell/runtime/BoatProjectileSearch.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/GameObjects.hpp"

#include <vector>

namespace Winshipping::Ps4::Shell {
namespace {

struct RemoteArray { std::uint64_t data{}; std::int32_t count{}; std::int32_t capacity{}; };

static_assert(sizeof(RemoteArray) == 16);
constexpr std::uint64_t ActorOwnerOffset = 0x158;
constexpr std::uint64_t ActorInstigatorOffset = 0x198;

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }
bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }
bool array(const RemoteArray& value, std::int32_t maximum) { return value.count >= 0 && value.count <= maximum && value.capacity >= value.count && value.capacity <= maximum * 2 && (!value.count || pointer(value.data)); }

template <typename Visitor> bool visitWorldActors(ProcessMemory& memory, std::uint64_t world, Visitor&& visit) {
    RemoteArray levels{};
    if (!read(memory, world + Offsets::WorldLevels, levels) || !array(levels, 1024)) return false;
    std::vector<std::uint64_t> levelPointers(static_cast<std::size_t>(levels.count));
    if (!levelPointers.empty() && memory.read(levels.data, MutableBytes{reinterpret_cast<std::uint8_t*>(levelPointers.data()), levelPointers.size() * sizeof(levelPointers[0])}) != 0) return false;
    std::size_t total{};
    for (const std::uint64_t level : levelPointers) {
        if (!pointer(level)) continue;
        RemoteArray entries{};
        if (!read(memory, level + Offsets::LevelActors, entries) || !array(entries, 65536)) return false;
        total += static_cast<std::size_t>(entries.count);
        if (total > 250000) return false;
        std::vector<std::uint64_t> actors(static_cast<std::size_t>(entries.count));
        if (!actors.empty() && memory.read(entries.data, MutableBytes{reinterpret_cast<std::uint8_t*>(actors.data()), actors.size() * sizeof(actors[0])}) != 0) return false;
        for (const std::uint64_t actor : actors) {
            if (pointer(actor) && visit(actor)) return true;
        }
    }
    return true;
}

}

bool collectWorldActorPointers(ProcessMemory& memory, std::uint64_t world, std::unordered_set<std::uint64_t>& actors) {
    actors.clear();
    return visitWorldActors(memory, world, [&actors](std::uint64_t actor) { actors.insert(actor); return false; });
}

std::uint64_t findNewOwnedBoatMissile(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t world, const std::unordered_set<std::uint64_t>& baseline, std::uint64_t pawn, std::uint64_t boat, std::uint64_t weapon) {
    Agent::GameObjects objects(memory, imageBase);
    if (!objects.valid()) return 0;
    std::uint64_t match{};
    const bool complete = visitWorldActors(memory, world, [&](std::uint64_t actor) {
        if (baseline.count(actor) || !objects.isA(actor, "B_Prj_Meatball_Missile_C")) return false;
        std::uint64_t owner{};
        std::uint64_t instigator{};
        if (!read(memory, actor + ActorOwnerOffset, owner) || !read(memory, actor + ActorInstigatorOffset, instigator)) return false;
        if (instigator != pawn && owner != pawn && owner != boat && owner != weapon) return false;
        match = actor;
        return true;
    });
    return complete ? match : 0;
}

}
