#include "world/WorldObjectScanner.hpp"
#include "world/WorldObjectPolicy.hpp"

#include "Config.hpp"
#include "Offsets.hpp"
#include "math/Finite.hpp"
#include "names/UnrealNamePool.hpp"

#include <algorithm>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace Winshipping::World {
namespace {

struct RemoteArray { std::uint64_t data{}; std::int32_t count{}; std::int32_t capacity{}; };
struct Vector3 { double x{}; double y{}; double z{}; };
struct ActorClass { std::uint64_t actor{}; std::uint64_t type{}; };

// Vending class RVAs from target build 43.11 CL-60803671.
constexpr std::uint64_t PhoenixVendingRva = 0x18F002A0;
constexpr std::uint64_t ClassicVendingRva = 0x18F15110;
constexpr std::uint64_t ItemCollectorRva = 0x18EFAD10;
constexpr std::uint64_t BuildingPropRva = 0x18F25470;
constexpr std::uint64_t PhoenixVendingTier = 0xBD0;
constexpr std::uint64_t CollectorItemCollections = 0xA00;
constexpr std::uint64_t CollectorUnitStride = 0x1A0;
constexpr std::uint64_t CollectorUnitOutputItem = 0x40;
constexpr std::uint64_t CollectorUnitOutputEntries = 0x48;
constexpr std::uint64_t CollectorEntryStride = 0x98;
constexpr std::uint64_t CollectorEntryItemDefinition = 0x10;
constexpr std::uint64_t ItemDefinitionDataList = 0x68;
constexpr std::uint64_t InstancedStructStride = 0x10;
constexpr std::uint64_t VehicleOccupancyFlags = 0x86A;

bool plausible(std::uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x0000800000000000ULL && (pointer & 7) == 0; }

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

bool verifyClassWithParent(ProcessMemory& memory, std::uint64_t type, std::uint64_t expectedParent) {
    const auto parent = read<std::uint64_t>(memory, type + Offsets::StructSuper);
    const auto cdo = read<std::uint64_t>(memory, type + Offsets::ClassDefaultObject);
    const auto cdoType = cdo && plausible(*cdo) ? read<std::uint64_t>(memory, *cdo + Offsets::ObjectClass) : std::nullopt;
    return parent && *parent == expectedParent && cdoType && *cdoType == type;
}

bool verifyClassWithNamedParent(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t type, std::string_view expectedParentName) {
    const auto parent = read<std::uint64_t>(memory, type + Offsets::StructSuper);
    const auto cdo = read<std::uint64_t>(memory, type + Offsets::ClassDefaultObject);
    const auto cdoType = cdo && plausible(*cdo) ? read<std::uint64_t>(memory, *cdo + Offsets::ObjectClass) : std::nullopt;
    const auto parentToken = parent && plausible(*parent) ? read<std::uint32_t>(memory, *parent + Offsets::ObjectName) : std::nullopt;
    return cdoType && *cdoType == type && parentToken && names.resolve(*parentToken) == std::optional<std::string>(expectedParentName);
}

std::optional<Unreal::ItemRarity> definitionRarity(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t definition) {
    if (!plausible(definition)) return std::nullopt;
    const auto components = read<RemoteArray>(memory, definition + ItemDefinitionDataList);
    if (!components || components->count < 1 || components->count > 64 || components->capacity < components->count || !plausible(components->data)) return std::nullopt;
    for (std::int32_t index = 0; index < components->count; ++index) {
        const std::uint64_t entry = components->data + static_cast<std::uint64_t>(index) * InstancedStructStride;
        const auto type = read<std::uint64_t>(memory, entry);
        const auto value = read<std::uint64_t>(memory, entry + 8);
        if (!type || !value || !plausible(*type) || !plausible(*value)) continue;
        const auto encodedName = read<std::uint32_t>(memory, *type + Offsets::ObjectName);
        const auto name = encodedName ? names.resolve(*encodedName) : std::nullopt;
        if (name != std::optional<std::string>("FortItemComponentData_Rarity")) continue;
        const auto rarity = read<std::uint8_t>(memory, *value);
        if (rarity && *rarity <= static_cast<std::uint8_t>(Unreal::ItemRarity::Unattainable)) return static_cast<Unreal::ItemRarity>(*rarity);
    }
    return std::nullopt;
}

std::optional<Unreal::ItemRarity> blueprintVendingRarity(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t actor, std::ostream* probe) {
    const auto collections = read<RemoteArray>(memory, actor + CollectorItemCollections);
    if (probe) *probe << "blueprint vending actor=0x" << std::hex << actor << std::dec << " collections=" << (collections ? collections->count : -1) << '\n';
    if (!collections || collections->count < 1 || collections->count > 16 || collections->capacity < collections->count || !plausible(collections->data)) return std::nullopt;
    std::optional<Unreal::ItemRarity> highest;
    for (std::int32_t slot = 0; slot < collections->count; ++slot) {
        const std::uint64_t unit = collections->data + static_cast<std::uint64_t>(slot) * CollectorUnitStride;
        const auto direct = read<std::uint64_t>(memory, unit + CollectorUnitOutputItem);
        const auto entries = read<RemoteArray>(memory, unit + CollectorUnitOutputEntries);
        if (probe) *probe << "blueprint vending slot=" << slot << " direct=0x" << std::hex << direct.value_or(0) << std::dec << " entries=" << (entries ? entries->count : -1) << '\n';
        if (!entries || entries->count < 1 || entries->count > 16 || entries->capacity < entries->count || !plausible(entries->data)) {
            const auto rarity = direct ? definitionRarity(memory, names, *direct) : std::nullopt;
            if (rarity && (!highest || *rarity > *highest)) highest = *rarity;
            continue;
        }
        for (std::int32_t index = 0; index < entries->count; ++index) {
            const auto definition = read<std::uint64_t>(memory, entries->data + static_cast<std::uint64_t>(index) * CollectorEntryStride + CollectorEntryItemDefinition);
            const auto rarity = definition ? definitionRarity(memory, names, *definition) : std::nullopt;
            if (rarity && (!highest || *rarity > *highest)) highest = *rarity;
            if (probe) {
                const auto encodedName = definition && plausible(*definition) ? read<std::uint32_t>(memory, *definition + Offsets::ObjectName) : std::nullopt;
                const auto name = encodedName ? names.resolve(*encodedName) : std::nullopt;
                *probe << "blueprint vending offer=" << slot << ':' << index << " name=" << name.value_or("<unresolved>") << " rarity=" << (rarity ? static_cast<int>(*rarity) : -1) << '\n';
            }
        }
    }
    if (probe) *probe << "blueprint vending highest rarity=" << (highest ? static_cast<int>(*highest) : -1) << '\n';
    return highest;
}

enum class ClassKind : std::uint8_t { Other, PhoenixVending, ClassicVending, BlueprintVending, Vehicle };

ClassKind classify(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t type, std::uint64_t phoenix, std::uint64_t classic, std::uint64_t collector, std::unordered_map<std::uint64_t, ClassKind>& cache) {
    if (!plausible(type)) return ClassKind::Other;
    if (const auto found = cache.find(type); found != cache.end()) return found->second;
    std::vector<std::uint64_t> path;
    std::unordered_set<std::uint64_t> visited;
    ClassKind kind = ClassKind::Other;
    for (std::uint64_t current = type; plausible(current) && visited.insert(current).second && path.size() < 48; current = read<std::uint64_t>(memory, current + Offsets::StructSuper).value_or(0)) {
        if (current == phoenix) { kind = ClassKind::PhoenixVending; break; }
        if (current == classic) { kind = ClassKind::ClassicVending; break; }
        if (const auto found = cache.find(current); found != cache.end()) { kind = found->second; break; }
        const auto encoded = names.valid() ? read<std::uint32_t>(memory, current + Offsets::ObjectName) : std::nullopt;
        const auto name = encoded ? names.resolve(*encoded) : std::nullopt;
        if (name == std::optional<std::string>("FortAthenaVehicle") && verifyClassWithNamedParent(memory, names, current, "FortPhysicsPawn")) { kind = ClassKind::Vehicle; break; }
        if (name == std::optional<std::string>("B_Athena_VendingMachine_C") && verifyClassWithParent(memory, current, collector)) { kind = ClassKind::BlueprintVending; break; }
        path.push_back(current);
    }
    for (const auto entry : path) cache[entry] = kind;
    cache[type] = kind;
    return kind;
}

VehicleType classifyVehicleType(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t type, std::unordered_map<std::uint64_t, VehicleType>& cache) {
    if (const auto found = cache.find(type); found != cache.end()) return found->second;
    VehicleType result = VehicleType::Other;
    std::unordered_set<std::uint64_t> visited;
    for (std::uint64_t current = type; plausible(current) && visited.insert(current).second && visited.size() <= 48; current = read<std::uint64_t>(memory, current + Offsets::StructSuper).value_or(0)) {
        if (const auto found = cache.find(current); found != cache.end()) { result = found->second; break; }
        const auto encoded = read<std::uint32_t>(memory, current + Offsets::ObjectName);
        const auto name = encoded ? names.resolve(*encoded) : std::nullopt;
        const auto matched = name ? vehicleTypeForClassName(*name) : std::nullopt;
        if (matched) { result = *matched; break; }
    }
    cache[type] = result;
    return result;
}

}

std::vector<Unreal::WorldObjectPosition> scan(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t world, std::ostream* probe) {
    std::vector<Unreal::WorldObjectPosition> objects;
    if (!plausible(imageBase) || !plausible(world)) return objects;
    const std::uint64_t phoenix = imageBase + PhoenixVendingRva;
    const std::uint64_t classic = imageBase + ClassicVendingRva;
    const bool phoenixValid = verifyClassWithParent(memory, phoenix, imageBase + ItemCollectorRva);
    const bool classicValid = verifyClassWithParent(memory, classic, imageBase + BuildingPropRva);
    Winshipping::Names::UnrealNamePool names(memory, imageBase);
    if (probe) *probe << "world-object classes: phoenix=" << phoenixValid << " classic=" << classicValid << " vehicle_name_lookup=" << names.valid() << '\n';
    if (!phoenixValid && !classicValid && !names.valid()) return objects;
    const auto levelsArray = read<RemoteArray>(memory, world + Offsets::WorldLevels);
    const auto levels = levelsArray ? readPointers(memory, *levelsArray) : std::nullopt;
    if (!levels) return objects;
    std::vector<ActorClass> actors;
    std::unordered_set<std::uint64_t> seen;
    for (const auto level : *levels) {
        if (!plausible(level)) continue;
        const auto actorArray = read<RemoteArray>(memory, level + Offsets::LevelActors);
        const auto members = actorArray ? readPointers(memory, *actorArray) : std::nullopt;
        if (!members) continue;
        for (const auto actor : *members) {
            if (actors.size() >= Config::MaximumActorCount) return {};
            if (plausible(actor) && seen.insert(actor).second) actors.push_back({actor, 0});
        }
    }
    std::unordered_map<std::uint64_t, ClassKind> classCache;
    std::unordered_map<std::uint64_t, VehicleType> vehicleTypeCache;
    std::unordered_map<std::uint64_t, std::size_t> observedClasses;
    for (std::size_t start = 0; start < actors.size(); start += 256) {
        const std::size_t end = std::min(start + 256, actors.size());
        std::vector<ReadRequest> reads;
        reads.reserve(end - start);
        for (std::size_t index = start; index < end; ++index) reads.push_back(ReadRequest{actors[index].actor + Offsets::ObjectClass, MutableBytes(reinterpret_cast<char*>(&actors[index].type), sizeof(actors[index].type))});
        if (memory.readBatch(MutableReadRequests(reads)) != 0) {
            for (std::size_t index = start; index < end; ++index) actors[index].type = read<std::uint64_t>(memory, actors[index].actor + Offsets::ObjectClass).value_or(0);
        }
        for (std::size_t index = start; index < end; ++index) {
            if (probe && plausible(actors[index].type)) ++observedClasses[actors[index].type];
            const ClassKind kind = classify(memory, names, actors[index].type, phoenixValid ? phoenix : 0, classicValid ? classic : 0, imageBase + ItemCollectorRva, classCache);
            if (kind == ClassKind::Other) continue;
            const auto root = read<std::uint64_t>(memory, actors[index].actor + Offsets::ActorRootComponent);
            const auto position = root && plausible(*root) ? read<Vector3>(memory, *root + Offsets::SceneComponentWorldLocation) : std::nullopt;
            if (!position || !Math::isFinite(position->x) || !Math::isFinite(position->y) || !Math::isFinite(position->z)) continue;
            std::optional<Unreal::ItemRarity> rarity;
            if (kind == ClassKind::PhoenixVending) {
                rarity = blueprintVendingRarity(memory, names, actors[index].actor, probe);
                const auto tier = read<std::int32_t>(memory, actors[index].actor + PhoenixVendingTier);
                if (!rarity && tier && *tier >= 0 && *tier <= static_cast<std::int32_t>(Unreal::ItemRarity::Unattainable)) rarity = static_cast<Unreal::ItemRarity>(*tier);
                if (probe) *probe << "phoenix vending actor=0x" << std::hex << actors[index].actor << std::dec << " tier=" << (tier ? *tier : -1) << '\n';
            }
            if (kind == ClassKind::BlueprintVending) rarity = blueprintVendingRarity(memory, names, actors[index].actor, probe);
            if (kind != ClassKind::Vehicle && probe) *probe << "vending location actor=0x" << std::hex << actors[index].actor << std::dec << " xyz=" << position->x << ',' << position->y << ',' << position->z << '\n';
            const auto occupancy = kind == ClassKind::Vehicle ? read<std::uint8_t>(memory, actors[index].actor + VehicleOccupancyFlags) : std::optional<std::uint8_t>{};
            const bool occupied = kind == ClassKind::Vehicle && occupiedFromVehicleFlags(occupancy);
            const VehicleType vehicleType = kind == ClassKind::Vehicle ? classifyVehicleType(memory, names, actors[index].type, vehicleTypeCache) : VehicleType::Other;
            objects.push_back({actors[index].actor, kind == ClassKind::Vehicle ? Unreal::WorldObjectKind::Vehicle : Unreal::WorldObjectKind::VendingMachine, rarity, position->x, position->y, position->z, occupied, vehicleType});
        }
    }
    if (probe) {
        *probe << "world-object name-pool valid=" << names.valid() << '\n';
        if (names.valid()) {
            for (const auto& [type, count] : observedClasses) {
                const auto encoded = read<std::uint32_t>(memory, type + Offsets::ObjectName);
                const auto name = encoded ? names.resolve(*encoded) : std::nullopt;
                if (const auto found = classCache.find(type); found != classCache.end() && found->second == ClassKind::Vehicle) {
                    const auto family = vehicleTypeCache.find(type);
                    const VehicleType vehicleType = family == vehicleTypeCache.end() ? VehicleType::Other : family->second;
                    *probe << "world-object vehicle class=" << name.value_or("<unresolved>") << " actor_count=" << count << " family=" << vehicleTypeDefinitions()[static_cast<std::size_t>(vehicleType)].key << " class=0x" << std::hex << type << std::dec << '\n';
                }
                if (name && (name->find("Vend") != std::string::npos || name->find("Machine") != std::string::npos || name->find("Collector") != std::string::npos || name->find("Dispens") != std::string::npos || name->find("Shop") != std::string::npos)) {
                    *probe << "world-object candidate class=" << *name << " actor_count=" << count << " class=0x" << std::hex << type << std::dec << '\n';
                    for (const auto& candidate : actors) {
                        if (candidate.type != type) continue;
                        const auto root = read<std::uint64_t>(memory, candidate.actor + Offsets::ActorRootComponent);
                        const auto location = root && plausible(*root) ? read<Vector3>(memory, *root + Offsets::SceneComponentWorldLocation) : std::nullopt;
                        if (location) *probe << "world-object candidate actor=0x" << std::hex << candidate.actor << std::dec << " xyz=" << location->x << ',' << location->y << ',' << location->z << '\n';
                    }
                }
                if (name && (name->find("VendingMachine") != std::string::npos || name->find("SCMachine") != std::string::npos)) {
                    std::uint64_t parent = type;
                    for (unsigned depth = 0; depth < 12 && plausible(parent); ++depth) {
                        const auto parentNameId = read<std::uint32_t>(memory, parent + Offsets::ObjectName);
                        const auto parentName = parentNameId ? names.resolve(*parentNameId) : std::nullopt;
                        *probe << "world-object vending ancestry depth=" << depth << " class=0x" << std::hex << parent << std::dec << " name=" << parentName.value_or("<unresolved>") << '\n';
                        parent = read<std::uint64_t>(memory, parent + Offsets::StructSuper).value_or(0);
                    }
                }
            }
        }
    }
    if (probe) *probe << "world-object scan: actors=" << actors.size() << " vending=" << std::count_if(objects.begin(), objects.end(), [](const auto& object) { return object.kind == Unreal::WorldObjectKind::VendingMachine; }) << " vehicles=" << std::count_if(objects.begin(), objects.end(), [](const auto& object) { return object.kind == Unreal::WorldObjectKind::Vehicle; }) << " occupied_vehicles=" << std::count_if(objects.begin(), objects.end(), [](const auto& object) { return object.kind == Unreal::WorldObjectKind::Vehicle && object.occupied; }) << '\n';
    return objects;
}

void refreshVehicleOccupancy(ProcessMemory& memory, std::vector<Unreal::WorldObjectPosition>& objects) {
    for (auto& object : objects) {
        if (object.kind != Unreal::WorldObjectKind::Vehicle) continue;
        const auto flags = read<std::uint8_t>(memory, object.actor + VehicleOccupancyFlags);
        object.occupied = occupiedFromVehicleFlags(flags);
    }
}

}
