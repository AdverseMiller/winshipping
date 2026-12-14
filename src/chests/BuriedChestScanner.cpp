#include "chests/BuriedChestScanner.hpp"
#include "chests/ChestClassIdentity.hpp"
#include "math/Finite.hpp"

#include "Config.hpp"
#include "Offsets.hpp"
#include "memory/ProcessMemory.hpp"
#include "names/UnrealNamePool.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <ostream>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Winshipping::Chests {
namespace {

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

struct Vector3 {
    double x{};
    double y{};
    double z{};
};

struct ActorClass {
    std::uint64_t actor{};
    std::uint64_t actorClass{};
};

struct LootUpgradeState {
    std::int32_t replicatedTier{};
    std::int32_t chosenUpgrade{};
};

constexpr std::uint8_t RaisedMask = 1U << 4;

bool plausible(std::uint64_t pointer) {
    return pointer >= 0x10000 && pointer < 0x0000800000000000ULL && (pointer & 7) == 0;
}

template <typename T>
std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    if (memory.read(address, MutableBytes(reinterpret_cast<char*>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

std::optional<std::vector<std::uint64_t>> readPointers(ProcessMemory& memory, const RemoteArray& array) {
    if (array.count < 0 || array.capacity < array.count || static_cast<std::size_t>(array.count) > Config::MaximumActorCount) return std::nullopt;
    if (!array.count) return std::vector<std::uint64_t>{};
    if (!plausible(array.data)) return std::nullopt;
    std::vector<std::uint64_t> pointers(static_cast<std::size_t>(array.count));
    if (memory.read(array.data, MutableBytes(reinterpret_cast<char*>(pointers.data()), pointers.size() * sizeof(std::uint64_t))) != 0) return std::nullopt;
    return pointers;
}

bool isContainerClass(ProcessMemory& memory, std::uint64_t actorClass, std::uint64_t containerClass, std::unordered_map<std::uint64_t, bool>& cache) {
    if (!plausible(actorClass)) return false;
    if (const auto found = cache.find(actorClass); found != cache.end()) return found->second;
    std::vector<std::uint64_t> ancestry;
    std::unordered_set<std::uint64_t> visited;
    std::uint64_t current = actorClass;
    bool matches = false;
    for (unsigned depth = 0; depth < 48 && plausible(current) && visited.insert(current).second; ++depth) {
        if (current == containerClass) { matches = true; break; }
        if (const auto found = cache.find(current); found != cache.end()) { matches = found->second; break; }
        ancestry.push_back(current);
        current = read<std::uint64_t>(memory, current + Offsets::StructSuper).value_or(0);
    }
    for (const auto ancestor : ancestry) cache[ancestor] = matches;
    cache[actorClass] = matches;
    return matches;
}

bool isPossibleSiteClass(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t actorClass, std::unordered_map<std::uint64_t, bool>& cache, std::ostream* probe) {
    if (!plausible(actorClass)) return false;
    if (const auto found = cache.find(actorClass); found != cache.end()) return found->second;
    const auto encodedName = read<std::uint32_t>(memory, actorClass + Offsets::ObjectName);
    const auto name = encodedName ? names.resolve(*encodedName) : std::nullopt;
    if (probe && name && (name->find("Buried") != std::string::npos || name->find("Sand_Spawner") != std::string::npos || name->find("Sprite") != std::string::npos)) *probe << "chest probe: site_candidate_class=0x" << std::hex << actorClass << std::dec << " name=" << *name << '\n';
    const auto defaultObject = name && isSandSpawnerName(*name) ? read<std::uint64_t>(memory, actorClass + Offsets::ClassDefaultObject) : std::nullopt;
    const auto defaultClass = defaultObject && plausible(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
    const bool valid = defaultClass && *defaultClass == actorClass;
    cache[actorClass] = valid;
    return valid;
}

std::optional<bool> lootChestRarity(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t actor, std::uint64_t actorClass, std::unordered_map<std::uint64_t, std::optional<bool>>& cache) {
    if (!plausible(actorClass)) return std::nullopt;
#if defined(WINSHIPPING_LINUX)
    const auto lootTierGroup = read<std::uint32_t>(memory, actor + Offsets::BuildingContainerSearchLootTierGroup);
    const auto lootTierGroupName = lootTierGroup ? names.resolve(*lootTierGroup) : std::nullopt;
    if (lootTierGroupName && isRareChestLootTierGroup(*lootTierGroupName)) {
        const auto defaultObject = read<std::uint64_t>(memory, actorClass + Offsets::ClassDefaultObject);
        const auto defaultClass = defaultObject && plausible(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
        if (defaultClass && *defaultClass == actorClass) return true;
    }
    const auto upgradeState = read<LootUpgradeState>(memory, actor + Offsets::BuildingContainerReplicatedLootTier);
    if (upgradeState && upgradeState->replicatedTier >= 2 && upgradeState->chosenUpgrade >= 0) {
        const auto name = read<std::uint32_t>(memory, actorClass + Offsets::ObjectName);
        const auto className = name ? names.resolve(*name) : std::nullopt;
        if (className == std::optional<std::string>("Tiered_Chest_Athena_C")) {
            const auto defaultObject = read<std::uint64_t>(memory, actorClass + Offsets::ClassDefaultObject);
            const auto defaultClass = defaultObject && plausible(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
            if (defaultClass && *defaultClass == actorClass) return true;
        }
    }
#endif
    if (const auto found = cache.find(actorClass); found != cache.end()) return found->second;
    const auto name = read<std::uint32_t>(memory, actorClass + Offsets::ObjectName);
    const auto className = name ? names.resolve(*name) : std::nullopt;
    auto rare = className ? chestRarityFromName(*className) : std::nullopt;
    if (rare) {
        const auto defaultObject = read<std::uint64_t>(memory, actorClass + Offsets::ClassDefaultObject);
        const auto defaultClass = defaultObject && plausible(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
        if (!defaultClass || *defaultClass != actorClass) rare.reset();
    }
    cache[actorClass] = rare;
    return rare;
}

}

ScanResult scan(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t world, std::ostream* probe, ScanScope scope) {
    ScanResult result;
    if (!plausible(imageBase) || !plausible(world)) return result;
    const auto containerClass = imageBase + Offsets::BuildingContainerClassRva;
    const auto encodedName = read<std::uint32_t>(memory, containerClass + Offsets::ObjectName);
    const auto defaultObject = read<std::uint64_t>(memory, containerClass + Offsets::ClassDefaultObject);
    const auto defaultClass = defaultObject && plausible(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
    Winshipping::Names::UnrealNamePool names(memory, imageBase);
    result.classVerified = names.valid() && encodedName && names.resolve(*encodedName) == std::optional<std::string>("BuildingContainer") && defaultClass && *defaultClass == containerClass;
    if (probe) *probe << "chest probe: class=0x" << std::hex << containerClass << std::dec << " verified=" << result.classVerified << '\n';
    if (!names.valid() || (!result.classVerified && scope == ScanScope::LootChests)) return result;
    const auto levelsArray = read<RemoteArray>(memory, world + Offsets::WorldLevels);
    const auto levels = levelsArray ? readPointers(memory, *levelsArray) : std::nullopt;
    if (!levels) return result;
    result.levels = levels->size();
    std::vector<ActorClass> actors;
    std::unordered_set<std::uint64_t> visitedActors;
    for (const auto level : *levels) {
        if (actors.size() >= Config::MaximumActorCount) break;
        if (!plausible(level)) continue;
        const auto actorArray = read<RemoteArray>(memory, level + Offsets::LevelActors);
        const auto members = actorArray ? readPointers(memory, *actorArray) : std::nullopt;
        if (!members) continue;
        for (const auto actor : *members) {
            if (actors.size() >= Config::MaximumActorCount) break;
            if (plausible(actor) && visitedActors.insert(actor).second) actors.push_back(ActorClass{actor, 0});
        }
    }
    if (actors.size() >= Config::MaximumActorCount) {
        if (probe) *probe << "chest probe: actor limit reached; scan incomplete\n";
        return result;
    }
    result.actors = actors.size();
    std::vector<ReadRequest> reads;
    reads.reserve(actors.size());
    for (auto& actor : actors) reads.push_back(ReadRequest{actor.actor + Offsets::ObjectClass, MutableBytes(reinterpret_cast<char*>(&actor.actorClass), sizeof(actor.actorClass))});
    if (memory.readBatch(MutableReadRequests(reads)) != 0) {
        for (auto& actor : actors) actor.actorClass = read<std::uint64_t>(memory, actor.actor + Offsets::ObjectClass).value_or(0);
    }
    std::unordered_map<std::uint64_t, bool> classCache;
    std::unordered_map<std::uint64_t, bool> siteClassCache;
    std::unordered_map<std::uint64_t, std::optional<bool>> chestClassCache;
    struct ClassCounts { std::size_t total{}, searched{}; };
    std::unordered_map<std::uint64_t, ClassCounts> containerClasses;
    for (const auto& actor : actors) {
        if (scope != ScanScope::LootChests && isPossibleSiteClass(memory, names, actor.actorClass, siteClassCache, probe)) {
            const auto root = read<std::uint64_t>(memory, actor.actor + Offsets::ActorRootComponent);
            const auto position = root && plausible(*root) ? read<Vector3>(memory, *root + Offsets::SceneComponentRelativeLocation) : std::nullopt;
            if (position && Winshipping::Math::isFinite(position->x) && Winshipping::Math::isFinite(position->y) && Winshipping::Math::isFinite(position->z)) {
                result.possibleSites.push_back(PossibleSite{actor.actor, position->x, position->y, position->z});
                if (probe) *probe << "chest probe: possible_site=0x" << std::hex << actor.actor << std::dec << " location=" << position->x << ',' << position->y << ',' << position->z << '\n';
            }
        }
        if (scope == ScanScope::PossibleSites || !result.classVerified) continue;
        if (!isContainerClass(memory, actor.actorClass, containerClass, classCache)) continue;
        ++result.containers;
        auto& counts = containerClasses[actor.actorClass];
        ++counts.total;
        const auto buriedFlags = read<std::uint8_t>(memory, actor.actor + Offsets::BuildingContainerBuriedFlags);
        const auto searchedFlags = read<std::uint8_t>(memory, actor.actor + Offsets::BuildingContainerSearchedFlags);
        if (searchedFlags && (*searchedFlags & Offsets::BuildingContainerSearchedMask)) ++counts.searched;
        const auto chestRarity = lootChestRarity(memory, names, actor.actor, actor.actorClass, chestClassCache);
        if (chestRarity && searchedFlags && !(*searchedFlags & Offsets::BuildingContainerSearchedMask)) {
            const auto root = read<std::uint64_t>(memory, actor.actor + Offsets::ActorRootComponent);
            const auto position = root && plausible(*root) ? read<Vector3>(memory, *root + Offsets::SceneComponentRelativeLocation) : std::nullopt;
#if defined(WINSHIPPING_LINUX)
            const auto hiddenFlags = root && plausible(*root) ? read<std::uint8_t>(memory, *root + Offsets::SceneComponentHiddenFlags) : std::nullopt;
            const bool visible = hiddenFlags && !(*hiddenFlags & Offsets::SceneComponentHiddenMask);
#else
            const bool visible = true;
#endif
            if (visible && position && Winshipping::Math::isFinite(position->x) && Winshipping::Math::isFinite(position->y) && Winshipping::Math::isFinite(position->z)) {
                result.lootChests.push_back(LootChest{actor.actor, actor.actorClass, position->x, position->y, position->z, *chestRarity});
            }
        }
        if (scope == ScanScope::LootChests) continue;
        if (!buriedFlags || !searchedFlags || !(*buriedFlags & Offsets::BuildingContainerBuriedMask) || (*searchedFlags & Offsets::BuildingContainerSearchedMask)) continue;
        const auto root = read<std::uint64_t>(memory, actor.actor + Offsets::ActorRootComponent);
        const auto position = root && plausible(*root) ? read<Vector3>(memory, *root + Offsets::SceneComponentRelativeLocation) : std::nullopt;
        if (!position || !Winshipping::Math::isFinite(position->x) || !Winshipping::Math::isFinite(position->y) || !Winshipping::Math::isFinite(position->z)) continue;
        result.buried.push_back(BuriedChest{actor.actor, actor.actorClass, position->x, position->y, position->z, static_cast<bool>(*buriedFlags & RaisedMask)});
        if (probe) *probe << "chest probe: actor=0x" << std::hex << actor.actor << " class=0x" << actor.actorClass << std::dec << " location=" << position->x << ',' << position->y << ',' << position->z << " raised=" << static_cast<bool>(*buriedFlags & RaisedMask) << '\n';
    }
    if (probe) {
        for (const auto& [actorClass, counts] : containerClasses) {
            const auto name = read<std::uint32_t>(memory, actorClass + Offsets::ObjectName);
            const auto className = name ? names.resolve(*name) : std::nullopt;
            *probe << "chest probe: container_class=0x" << std::hex << actorClass << " name_index=0x" << name.value_or(0) << std::dec << " name=" << className.value_or("<unresolved>") << " count=" << counts.total << " searched=" << counts.searched << '\n';
        }
    }
    if (probe) {
        *probe << "chest probe: levels=" << result.levels << " actors=" << result.actors << " containers=" << result.containers << " unsearched_buried=" << result.buried.size() << " loot_chests=" << result.lootChests.size() << " possible_sites=" << result.possibleSites.size() << '\n';
    }
    return result;
}

void refreshLootChests(ProcessMemory& memory, std::vector<LootChest>& chests) {
    struct LiveState { std::uint64_t actorClass{}; std::uint64_t root{}; std::uint8_t searchedFlags{}; bool valid{}; };
    std::vector<LiveState> states(chests.size());
    std::vector<ReadRequest> requests;
    requests.reserve(chests.size() * 3);
    for (std::size_t index = 0; index < chests.size(); ++index) {
        requests.push_back(ReadRequest{chests[index].actor + Offsets::ObjectClass, MutableBytes(reinterpret_cast<char*>(&states[index].actorClass), sizeof(states[index].actorClass))});
        requests.push_back(ReadRequest{chests[index].actor + Offsets::BuildingContainerSearchedFlags, MutableBytes(reinterpret_cast<char*>(&states[index].searchedFlags), sizeof(states[index].searchedFlags))});
#if defined(WINSHIPPING_LINUX)
        requests.push_back(ReadRequest{chests[index].actor + Offsets::ActorRootComponent, MutableBytes(reinterpret_cast<char*>(&states[index].root), sizeof(states[index].root))});
#endif
    }
    if (!requests.empty() && memory.readBatch(MutableReadRequests(requests)) == 0) {
        for (auto& state : states) state.valid = true;
    } else {
        for (std::size_t index = 0; index < chests.size(); ++index) {
            const auto actorClass = read<std::uint64_t>(memory, chests[index].actor + Offsets::ObjectClass);
            const auto searchedFlags = read<std::uint8_t>(memory, chests[index].actor + Offsets::BuildingContainerSearchedFlags);
#if defined(WINSHIPPING_LINUX)
            const auto root = read<std::uint64_t>(memory, chests[index].actor + Offsets::ActorRootComponent);
            if (actorClass && searchedFlags && root) states[index] = LiveState{*actorClass, *root, *searchedFlags, true};
#else
            if (actorClass && searchedFlags) states[index] = LiveState{*actorClass, 0, *searchedFlags, true};
#endif
        }
    }
#if defined(WINSHIPPING_LINUX)
    std::vector<std::uint8_t> hiddenFlags(chests.size(), Offsets::SceneComponentHiddenMask);
    requests.clear();
    for (std::size_t index = 0; index < chests.size(); ++index) {
        if (!states[index].valid || !plausible(states[index].root)) continue;
        requests.push_back(ReadRequest{states[index].root + Offsets::SceneComponentHiddenFlags, MutableBytes(reinterpret_cast<char*>(&hiddenFlags[index]), sizeof(hiddenFlags[index]))});
    }
    if (!requests.empty() && memory.readBatch(MutableReadRequests(requests)) != 0) {
        for (std::size_t index = 0; index < chests.size(); ++index) {
            if (!states[index].valid || !plausible(states[index].root)) continue;
            hiddenFlags[index] = read<std::uint8_t>(memory, states[index].root + Offsets::SceneComponentHiddenFlags).value_or(Offsets::SceneComponentHiddenMask);
        }
    }
#endif
    std::size_t index = 0;
    chests.erase(std::remove_if(chests.begin(), chests.end(), [&](const LootChest& chest) {
        const auto current = index++;
        const auto& state = states[current];
#if defined(WINSHIPPING_LINUX)
        if (hiddenFlags[current] & Offsets::SceneComponentHiddenMask) return true;
#endif
        return !state.valid || state.actorClass != chest.actorClass || (state.searchedFlags & Offsets::BuildingContainerSearchedMask);
    }), chests.end());
}

}
