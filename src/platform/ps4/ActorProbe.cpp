#include "platform/ps4/ActorProbe.hpp"

#include "Offsets.hpp"
#include "chests/ChestClassIdentity.hpp"
#include "math/Finite.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace Winshipping::Ps4 {
namespace {

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

struct ClassInfo {
    std::string name;
    World::VehicleType vehicleType{World::VehicleType::Other};
    bool container{};
    bool vehicle{};
    bool vending{};
    bool supplyDrop{};
    bool collector{};
};

static_assert(sizeof(RemoteArray) == 16);
static_assert(sizeof(Overlay::Vector3) == 24);
constexpr std::size_t InlineNameBytes = 64;

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

template <typename T> std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    if (memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) != 0) return std::nullopt;
    return value;
}

bool validArray(const RemoteArray& array, std::int32_t maximumCount, std::int32_t maximumCapacity) { return array.count >= 0 && array.count <= maximumCount && array.capacity >= array.count && array.capacity <= maximumCapacity && (!array.count || validPointer(array.data)); }

bool validPosition(const Overlay::Vector3& point) { return Math::isFinite(point.x) && Math::isFinite(point.y) && Math::isFinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }

class NamePool {
  public:
    NamePool(ProcessMemory& memory, std::uint64_t imageBase) : memory_(memory), table_(imageBase + Offsets::GNames + 8) {
        std::array<std::uint32_t, 2> metadata{};
        if (memory_.read(table_ - 8, MutableBytes{reinterpret_cast<std::uint8_t*>(metadata.data()), sizeof(metadata)}) != 0) {
            const auto block = read<std::uint32_t>(memory_, table_ - 8);
            const auto cursor = read<std::uint32_t>(memory_, table_ - 4);
            if (!block || !cursor) return;
            metadata = {*block, *cursor};
        }
        if (metadata[0] > 0x4000 || metadata[1] > 0x20000) return;
        currentBlock_ = metadata[0];
        valid_ = byIndex(0) == std::optional<std::string>{"None"};
    }

    bool valid() const { return valid_; }

    std::optional<std::string> byIndex(std::uint32_t index) {
        if ((index >> 16) > currentBlock_) return std::nullopt;
        if (const auto found = cache_.find(index); found != cache_.end()) return found->second;
        const auto block = read<std::uint64_t>(memory_, table_ + static_cast<std::uint64_t>(index >> 16) * 8);
        if (!block || !validPointer(*block)) return std::nullopt;
        const std::uint64_t address = *block + static_cast<std::uint64_t>(index & 0xFFFFU) * 2;
        std::array<std::uint8_t, InlineNameBytes + sizeof(std::uint16_t)> inlineName{};
        const bool inlineReady = memory_.read(address, MutableBytes{inlineName}) == 0;
        std::uint16_t header{};
        if (inlineReady) std::memcpy(&header, inlineName.data(), sizeof(header));
        else {
            const auto fallback = read<std::uint16_t>(memory_, address);
            if (!fallback) return std::nullopt;
            header = *fallback;
        }
        if (header & 1U) return std::nullopt;
        const std::size_t length = header >> 6;
        if (!length || length > 256) return std::nullopt;
        std::string name(length, '\0');
        if (inlineReady && length <= InlineNameBytes) std::memcpy(name.data(), inlineName.data() + sizeof(header), length);
        else if (memory_.read(address + sizeof(header), MutableBytes{reinterpret_cast<std::uint8_t*>(name.data()), name.size()}) != 0) return std::nullopt;
        if (!std::all_of(name.begin(), name.end(), [](unsigned char character) { return character >= 0x20 && character < 0x7F; })) return std::nullopt;
        cache_.emplace(index, name);
        return name;
    }

    std::optional<std::string> objectName(std::uint64_t object) {
        const auto index = read<std::uint32_t>(memory_, object + Offsets::ObjectName);
        return index ? byIndex(*index) : std::nullopt;
    }

  private:
    ProcessMemory& memory_;
    std::uint64_t table_{};
    std::uint32_t currentBlock_{};
    bool valid_{};
    std::unordered_map<std::uint32_t, std::string> cache_;
};

ClassInfo inspectClass(ProcessMemory& memory, NamePool& names, std::uint64_t type) {
    ClassInfo info;
    std::unordered_set<std::uint64_t> seen;
    for (std::size_t depth = 0; depth < 48 && validPointer(type) && seen.insert(type).second; ++depth) {
        const auto index = read<std::uint32_t>(memory, type + Offsets::ObjectName);
        if (!index) break;
        const std::string name = names.byIndex(*index).value_or("");
        if (!depth) info.name = name;
        if (const auto vehicleType = World::vehicleTypeForClassName(name)) info.vehicleType = *vehicleType;
        if (name == "BuildingContainer") info.container = true;
        if (name == "FortAthenaVehicle") info.vehicle = true;
        if (name == "BuildingProp_VendingMachine") info.vending = true;
        if (name == "BuildingPhoenixItemCollectorActor") info.vending = true;
        if (name == "BuildingItemCollectorActor") info.collector = true;
        if (name == "FortAthenaSupplyDrop") info.supplyDrop = true;
        const auto parent = read<std::uint64_t>(memory, type + Offsets::StructSuper);
        if (!parent) break;
        type = *parent;
    }
    if (info.name == "B_Athena_VendingMachine_C" && info.collector) info.vending = true;
    return info;
}

std::uint64_t verifiedLlamaClass(ProcessMemory& memory, NamePool& names, const WorldProbe& world, std::unordered_map<std::uint64_t, ClassInfo>& classes) {
    const auto mapInfo = read<std::uint64_t>(memory, world.gameState + Offsets::GameStateMapInfo);
    if (!mapInfo || !validPointer(*mapInfo)) return 0;
    const auto mapInfoType = read<std::uint64_t>(memory, *mapInfo + Offsets::ObjectClass);
    if (!mapInfoType || !validPointer(*mapInfoType)) return 0;
    if (names.objectName(*mapInfoType) != std::optional<std::string>{"FortAthenaMapInfo"}) return 0;
    const auto llamaClass = read<std::uint64_t>(memory, *mapInfo + Offsets::MapInfoLlamaClass);
    if (!llamaClass || !validPointer(*llamaClass)) return 0;
    auto found = classes.find(*llamaClass);
    if (found == classes.end()) found = classes.emplace(*llamaClass, inspectClass(memory, names, *llamaClass)).first;
    if (!found->second.supplyDrop) return 0;
    const auto defaultObject = read<std::uint64_t>(memory, *llamaClass + Offsets::ClassDefaultObject);
    const auto defaultClass = defaultObject && validPointer(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
    return defaultClass && *defaultClass == *llamaClass ? *llamaClass : 0;
}

std::optional<ActorProbeEntry> inspectActor(ProcessMemory& memory, NamePool& names, std::uint64_t actor, std::uint64_t llamaClass, std::unordered_map<std::uint64_t, ClassInfo>& classes, ActorProbeResult& result, bool includeOrdinaryChests) {
    const auto type = read<std::uint64_t>(memory, actor + Offsets::ObjectClass);
    if (!type || !validPointer(*type)) { ++result.unreadableActors; return std::nullopt; }
    auto found = classes.find(*type);
    if (found == classes.end()) found = classes.emplace(*type, inspectClass(memory, names, *type)).first;
    const ClassInfo& info = found->second;
    ActorProbeEntry entry;
    entry.actor = actor;
    entry.type = *type;
    entry.className = info.name.empty() ? "<unresolved>" : info.name;
    entry.vehicleType = info.vehicleType;
    if (llamaClass && *type == llamaClass) {
        const auto offset = read<float>(memory, actor + Offsets::AthenaSupplyDropSpawnOffsetZ);
        if (!offset || !Math::isFinite(*offset) || *offset < 1.0f || *offset > 1000.0f) { ++result.skippedState; return std::nullopt; }
        entry.kind = ActorKind::Llama;
        entry.llamaSpawnOffset = *offset;
    } else if (info.container) {
        const auto searched = read<std::uint8_t>(memory, actor + Offsets::BuildingContainerSearchedFlags);
        const auto buried = read<std::uint8_t>(memory, actor + Offsets::BuildingContainerBuriedFlags);
        if (!searched || !buried) { ++result.skippedState; return std::nullopt; }
        entry.rareChest = Chests::chestRarityFromName(info.name);
        entry.buried = (*buried & Offsets::BuildingContainerBuriedMask) != 0;
        if (!entry.rareChest && !entry.buried && !includeOrdinaryChests) return std::nullopt;
        entry.kind = ActorKind::Chest;
        entry.searched = (*searched & Offsets::BuildingContainerSearchedMask) != 0;
    } else if (info.vending) entry.kind = ActorKind::VendingMachine;
    else if (info.vehicle) {
        const auto flags = read<std::uint8_t>(memory, actor + Offsets::AthenaVehicleOccupancyFlags);
        if (!flags) { ++result.skippedState; return std::nullopt; }
        entry.kind = ActorKind::Vehicle;
        entry.occupied = (*flags & (Offsets::AthenaVehicleHasDriverMask | Offsets::AthenaVehicleHasPassengersMask)) != 0;
    } else return std::nullopt;
    const auto root = read<std::uint64_t>(memory, actor + Offsets::ActorRootComponent);
    if (!root || !validPointer(*root)) { ++result.unreadableActors; return entry; }
    entry.root = *root;
    const auto parent = read<std::uint64_t>(memory, *root + Offsets::SceneComponentAttachParent);
    const auto location = read<Overlay::Vector3>(memory, *root + Offsets::SceneComponentRelativeLocation);
    if (parent && location && validPosition(*location)) { entry.unattached = !*parent; entry.relativePosition = *location; }
    else ++result.unreadableActors;
    return entry;
}

}

std::optional<ActorProbeResult> probeActors(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, std::string& error, std::size_t actorLimit, bool includeOrdinaryChests, std::size_t sampleOffset) {
    if (actorLimit == 0 || actorLimit > 4096) { error = "PS4 actor limit must be between 1 and 4096"; return std::nullopt; }
    NamePool names(memory, imageBase);
    if (!names.valid()) { error = "PS4 plaintext FNamePool did not pass its None entry check"; return std::nullopt; }
    const auto levels = read<RemoteArray>(memory, world.world + Offsets::WorldLevels);
    if (!levels || !validArray(*levels, 1024, 2048)) { error = "PS4 Levels array is unreadable or has invalid bounds"; return std::nullopt; }
    ActorProbeResult result;
    result.levels = static_cast<std::size_t>(levels->count);
    std::vector<std::uint64_t> levelPointers(result.levels);
    if (!levelPointers.empty() && memory.read(levels->data, MutableBytes{reinterpret_cast<std::uint8_t*>(levelPointers.data()), levelPointers.size() * sizeof(levelPointers[0])}) != 0) { error = "PS4 Levels entries became unreadable"; return std::nullopt; }
    std::unordered_map<std::uint64_t, ClassInfo> classes;
    const std::uint64_t llamaClass = verifiedLlamaClass(memory, names, world, classes);
    result.llamaClassValidated = llamaClass != 0;
    struct LevelSample {
        std::uint64_t level{};
        RemoteArray array{};
        std::size_t rawCount{};
    };
    std::vector<LevelSample> sampledLevels;
    std::size_t totalActors{};
    for (const std::uint64_t level : levelPointers) {
        if (!validPointer(level)) { ++result.unreadableActors; continue; }
        const auto array = read<RemoteArray>(memory, level + Offsets::LevelActors);
        if (!array || !validArray(*array, 65536, 131072)) { ++result.unreadableActors; continue; }
        const std::size_t rawCount = std::min<std::size_t>(static_cast<std::size_t>(array->count), 8192);
        sampledLevels.push_back(LevelSample{level, *array, rawCount});
        totalActors += rawCount;
        if (rawCount < static_cast<std::size_t>(array->count)) result.truncated = true;
    }
    std::unordered_set<std::uint64_t> seen;
    const std::size_t target = std::min(actorLimit, totalActors);
    std::size_t cumulativeActors{};
    std::size_t assigned{};
    for (const LevelSample& level : sampledLevels) {
        cumulativeActors += level.rawCount;
        const std::size_t quota = totalActors ? cumulativeActors * target / totalActors : 0;
        const std::size_t count = quota - assigned;
        assigned = quota;
        if (count < static_cast<std::size_t>(level.array.count)) result.truncated = true;
        if (!count) continue;
        const std::size_t rawCount = level.rawCount;
        std::vector<std::uint64_t> rawActors(rawCount);
        if (memory.read(level.array.data, MutableBytes{reinterpret_cast<std::uint8_t*>(rawActors.data()), rawActors.size() * sizeof(rawActors[0])}) != 0) { ++result.unreadableActors; continue; }
        for (std::size_t index = 0; index < count; ++index) {
            const std::size_t sampled = count == rawCount ? index : count == 1 ? rawCount / 2 : index * (rawCount - 1) / (count - 1);
            const std::uint64_t actor = rawActors[(sampled + sampleOffset) % rawCount];
            if (!validPointer(actor) || !seen.insert(actor).second) continue;
            ++result.scannedActors;
            if (auto entry = inspectActor(memory, names, actor, llamaClass, classes, result, includeOrdinaryChests)) result.actors.push_back(std::move(*entry));
        }
        const auto confirmed = read<RemoteArray>(memory, level.level + Offsets::LevelActors);
        if (!confirmed || confirmed->data != level.array.data) { error = "PS4 actor array storage changed during actor probe"; return std::nullopt; }
        if (confirmed->count != level.array.count || confirmed->capacity != level.array.capacity) result.arrayDrifted = true;
    }
    return result;
}

}
