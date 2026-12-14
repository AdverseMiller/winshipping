#include "platform/ps4/PickupProbe.hpp"

#include "Offsets.hpp"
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

struct RemoteInstancedStruct {
    std::uint64_t type{};
    std::uint64_t data{};
};

static_assert(sizeof(RemoteArray) == 16);
static_assert(sizeof(RemoteInstancedStruct) == 16);
static_assert(sizeof(Overlay::Vector3) == 24);
constexpr std::size_t MaximumCachedPickupClasses = 1024;
constexpr std::size_t MaximumCachedDefinitions = 256;
constexpr std::size_t InlineNameBytes = 64;

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

template <typename T> std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    if (memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) != 0) return std::nullopt;
    return value;
}

bool validArray(const RemoteArray& array, std::int32_t maximumCount, std::int32_t maximumCapacity) { return array.count >= 0 && array.count <= maximumCount && array.capacity >= array.count && array.capacity <= maximumCapacity && (!array.count || validPointer(array.data)); }

bool validPosition(const Overlay::Vector3& point) { return Math::isFinite(point.x) && Math::isFinite(point.y) && Math::isFinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }

void appendUtf8(std::string& output, std::uint32_t value) {
    if (value < 0x80) output.push_back(static_cast<char>(value));
    else if (value < 0x800) { output.push_back(static_cast<char>(0xC0 | (value >> 6))); output.push_back(static_cast<char>(0x80 | (value & 0x3F))); }
    else if (value < 0x10000) { output.push_back(static_cast<char>(0xE0 | (value >> 12))); output.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F))); output.push_back(static_cast<char>(0x80 | (value & 0x3F))); }
    else { output.push_back(static_cast<char>(0xF0 | (value >> 18))); output.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3F))); output.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F))); output.push_back(static_cast<char>(0x80 | (value & 0x3F))); }
}

class Ps4NamePool {
  public:
    Ps4NamePool(ProcessMemory& memory, std::uint64_t imageBase) : memory_(memory), table_(imageBase + Offsets::GNames + 8) {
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
        const auto address = *block + static_cast<std::uint64_t>(index & 0xFFFFU) * 2;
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

bool pickupClass(ProcessMemory& memory, Ps4NamePool& names, std::uint64_t type, std::unordered_map<std::uint64_t, bool>& cache, const std::unordered_set<std::uint64_t>* confirmed) {
    if (confirmed && confirmed->find(type) != confirmed->end()) return true;
    if (const auto found = cache.find(type); found != cache.end()) return found->second;
    std::array<std::uint64_t, 12> chain{};
    std::size_t depth{};
    bool isPickup{};
    while (validPointer(type) && depth < chain.size()) {
        if (confirmed && confirmed->find(type) != confirmed->end()) { isPickup = true; break; }
        if (const auto found = cache.find(type); found != cache.end()) { isPickup = found->second; break; }
        if (std::find(chain.begin(), chain.begin() + depth, type) != chain.begin() + depth) break;
        chain[depth++] = type;
        const auto index = read<std::uint32_t>(memory, type + Offsets::ObjectName);
        if (!index) break;
        if (names.byIndex(*index) == std::optional<std::string>{"FortPickup"}) { isPickup = true; break; }
        const auto parent = read<std::uint64_t>(memory, type + Offsets::StructSuper);
        if (!parent) break;
        type = *parent;
    }
    for (std::size_t index = 0; index < depth; ++index) {
        cache[chain[index]] = isPickup;
    }
    return isPickup;
}

std::optional<std::string> textSource(ProcessMemory& memory, std::uint64_t text, std::uint64_t offset) {
    const auto source = read<RemoteArray>(memory, text + offset);
    if (!source || !validArray(*source, 256, 1024) || !source->count) return std::nullopt;
    std::vector<char16_t> characters(static_cast<std::size_t>(source->count));
    if (memory.read(source->data, MutableBytes{reinterpret_cast<std::uint8_t*>(characters.data()), characters.size() * sizeof(char16_t)}) != 0) return std::nullopt;
    while (!characters.empty() && characters.back() == u'\0') characters.pop_back();
    if (characters.empty()) return std::nullopt;
    std::string result;
    for (std::size_t index = 0; index < characters.size(); ++index) {
        std::uint32_t codepoint = characters[index];
        if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
            if (++index == characters.size() || characters[index] < 0xDC00 || characters[index] > 0xDFFF) return std::nullopt;
            codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (characters[index] - 0xDC00);
        } else if (codepoint >= 0xDC00 && codepoint <= 0xDFFF) return std::nullopt;
        if (codepoint < 0x20 || codepoint == 0x7F) return std::nullopt;
        appendUtf8(result, codepoint);
    }
    return result;
}

std::optional<std::string> itemDisplayName(ProcessMemory& memory, std::uint64_t definition) {
    const auto text = read<std::uint64_t>(memory, definition + Offsets::ItemDefinitionItemName);
    if (!text || !validPointer(*text)) return std::nullopt;
    if (const auto sdk = textSource(memory, *text, Offsets::TextDataString)) return sdk;
    return textSource(memory, *text, 0x20);
}

std::optional<Unreal::ItemRarity> itemRarity(ProcessMemory& memory, Ps4NamePool& names, std::uint64_t definition) {
    const auto list = read<RemoteArray>(memory, definition + Offsets::ItemDefinitionDataList);
    if (!list || !validArray(*list, 128, 256) || !list->count) return std::nullopt;
    std::vector<RemoteInstancedStruct> entries(static_cast<std::size_t>(list->count));
    if (memory.read(list->data, MutableBytes{reinterpret_cast<std::uint8_t*>(entries.data()), entries.size() * sizeof(entries[0])}) != 0) return std::nullopt;
    for (const RemoteInstancedStruct& entry : entries) {
        if (!validPointer(entry.type) || !validPointer(entry.data)) continue;
        if (names.objectName(entry.type) != std::optional<std::string>{"FortItemComponentData_Rarity"}) continue;
        const auto value = read<std::uint8_t>(memory, entry.data);
        if (value && *value <= static_cast<std::uint8_t>(Unreal::ItemRarity::Unattainable)) return static_cast<Unreal::ItemRarity>(*value);
    }
    return std::nullopt;
}

using DefinitionInfo = PickupDefinitionMetadata;

struct PickupFields {
    std::uint8_t flags{};
    std::uint64_t definition{};
    std::uint64_t root{};
    bool readable{};
};

struct PickupRootFields { std::uint64_t parent{}; Overlay::Vector3 location{}; };
constexpr std::size_t PickupRootWindowBytes = Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent + sizeof(Overlay::Vector3);
static_assert(Offsets::SceneComponentRelativeLocation > Offsets::SceneComponentAttachParent && PickupRootWindowBytes <= 4096);

std::optional<PickupRootFields> readPickupRoot(ProcessMemory& memory, std::uint64_t root) {
    PickupRootFields fields;
    std::array<std::uint8_t, PickupRootWindowBytes> window{};
    if (memory.read(root + Offsets::SceneComponentAttachParent, MutableBytes{window}) == 0) {
        std::memcpy(&fields.parent, window.data(), sizeof(fields.parent));
        std::memcpy(&fields.location, window.data() + Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent, sizeof(fields.location));
        return fields;
    }
    const auto parent = read<std::uint64_t>(memory, root + Offsets::SceneComponentAttachParent);
    const auto location = read<Overlay::Vector3>(memory, root + Offsets::SceneComponentRelativeLocation);
    if (!parent || !location) return std::nullopt;
    return PickupRootFields{*parent, *location};
}

std::optional<bool> weaponDefinitionClass(ProcessMemory& memory, Ps4NamePool& names, std::uint64_t definition) {
    auto type = read<std::uint64_t>(memory, definition + Offsets::ObjectClass);
    if (!type || !validPointer(*type)) return std::nullopt;
    std::unordered_set<std::uint64_t> seen;
    bool weaponAncestor{};
    for (std::size_t depth = 0; depth < 48 && validPointer(*type) && seen.insert(*type).second; ++depth) {
        const auto name = names.objectName(*type);
        if (!name) return std::nullopt;
        if (*name == "FortWeaponItemDefinition") weaponAncestor = true;
        if (*name == "FortWorldItemDefinition") return weaponAncestor;
        type = read<std::uint64_t>(memory, *type + Offsets::StructSuper);
        if (!type) return std::nullopt;
    }
    return std::nullopt;
}

DefinitionInfo definitionInfo(ProcessMemory& memory, Ps4NamePool& names, std::uint64_t definition) {
    DefinitionInfo info;
    const auto display = itemDisplayName(memory, definition);
    if (display) info.name = *display;
    else if (const auto internal = names.objectName(definition)) info.name = *internal;
    info.rarity = itemRarity(memory, names, definition);
    const auto weapon = weaponDefinitionClass(memory, names, definition);
    info.isWeapon = weapon.value_or(false);
    info.complete = display.has_value() && info.rarity.has_value() && weapon.has_value();
    return info;
}

void inspectActors(ProcessMemory& memory, Ps4NamePool& names, const std::vector<std::uint64_t>& actors, PickupProbeResult& result, std::unordered_map<std::uint64_t, bool>& classCache, std::unordered_map<std::uint64_t, DefinitionInfo>& definitionCache, std::unordered_set<std::uint64_t>& seen, const std::unordered_set<std::uint64_t>* confirmedClasses, const std::unordered_map<std::uint64_t, DefinitionInfo>* confirmedDefinitions) {
    std::vector<std::uint64_t> classes(actors.size());
    std::vector<ReadRequest> requests;
    requests.reserve(actors.size());
    for (std::size_t index = 0; index < actors.size(); ++index) if (validPointer(actors[index])) requests.push_back(ReadRequest{actors[index] + Offsets::ObjectClass, MutableBytes{reinterpret_cast<std::uint8_t*>(&classes[index]), sizeof(classes[index])}});
    if (!requests.empty() && memory.readBatch(MutableReadRequests{requests}) != 0) {
        for (std::size_t index = 0; index < actors.size(); ++index) {
            classes[index] = 0;
            if (validPointer(actors[index])) memory.read(actors[index] + Offsets::ObjectClass, MutableBytes{reinterpret_cast<std::uint8_t*>(&classes[index]), sizeof(classes[index])});
        }
    }
    std::vector<std::size_t> pickupIndexes;
    for (std::size_t index = 0; index < actors.size(); ++index) {
        const std::uint64_t actor = actors[index];
        if (!validPointer(actor) || !seen.insert(actor).second) continue;
        ++result.scannedActors;
        if (!validPointer(classes[index])) { ++result.unreadableActors; continue; }
        if (!pickupClass(memory, names, classes[index], classCache, confirmedClasses)) continue;
        ++result.pickupActors;
        pickupIndexes.push_back(index);
    }
    std::vector<PickupFields> fields(actors.size());
    requests.clear();
    requests.reserve(pickupIndexes.size() * 3);
    for (const std::size_t index : pickupIndexes) {
        const std::uint64_t actor = actors[index];
        requests.push_back(ReadRequest{actor + Offsets::ActorRootComponent, MutableBytes{reinterpret_cast<std::uint8_t*>(&fields[index].root), sizeof(fields[index].root)}});
        requests.push_back(ReadRequest{actor + Offsets::PickupFlags, MutableBytes{&fields[index].flags, sizeof(fields[index].flags)}});
        requests.push_back(ReadRequest{actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, MutableBytes{reinterpret_cast<std::uint8_t*>(&fields[index].definition), sizeof(fields[index].definition)}});
    }
    const bool fieldsBatchReady = requests.empty() || memory.readBatch(MutableReadRequests{requests}) == 0;
    for (const std::size_t index : pickupIndexes) {
        const std::uint64_t actor = actors[index];
        PickupFields& values = fields[index];
        if (fieldsBatchReady) values.readable = true;
        else {
            values = {};
            values.readable = memory.read(actor + Offsets::ActorRootComponent, MutableBytes{reinterpret_cast<std::uint8_t*>(&values.root), sizeof(values.root)}) == 0 && memory.read(actor + Offsets::PickupFlags, MutableBytes{&values.flags, sizeof(values.flags)}) == 0 && memory.read(actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, MutableBytes{reinterpret_cast<std::uint8_t*>(&values.definition), sizeof(values.definition)}) == 0;
        }
        if (!values.readable || !validPointer(values.definition)) { ++result.unreadableActors; continue; }
        if (values.flags & Offsets::PickupPickedUpMask) continue;
        auto found = definitionCache.find(values.definition);
        if (found == definitionCache.end() && confirmedDefinitions) {
            const auto confirmed = confirmedDefinitions->find(values.definition);
            if (confirmed != confirmedDefinitions->end()) found = definitionCache.emplace(values.definition, confirmed->second).first;
        }
        if (found == definitionCache.end()) {
            found = definitionCache.emplace(values.definition, definitionInfo(memory, names, values.definition)).first;
        }
        PickupProbeEntry pickup{actor, validPointer(values.root) ? values.root : 0, values.definition, found->second.name, found->second.rarity, std::nullopt, false, found->second.isWeapon};
        if (pickup.name.empty()) { pickup.name = "Unknown pickup"; ++result.unknownNames; }
        if (!pickup.rarity) ++result.unknownRarities;
        if (pickup.root) {
            const auto root = readPickupRoot(memory, pickup.root);
            if (root && validPosition(root->location)) { pickup.unattached = !root->parent; pickup.relativePosition = root->location; }
        }
        result.pickups.push_back(std::move(pickup));
    }
}

}

std::optional<PickupProbeResult> probePickups(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, std::string& error, std::size_t actorLimit, std::size_t samplePhase, PickupMetadataCache* metadata) {
    if (actorLimit == 0 || actorLimit > 4096) { error = "PS4 pickup actor limit must be between 1 and 4096"; return std::nullopt; }
    if (metadata) metadata->resetForWorld(world.world, world.gameState, imageBase);
    Ps4NamePool names(memory, imageBase);
    if (!names.valid()) { error = "PS4 plaintext FNamePool did not pass its None entry check"; return std::nullopt; }
    const auto levels = read<RemoteArray>(memory, world.world + Offsets::WorldLevels);
    if (!levels || !validArray(*levels, 64, 128)) { error = "PS4 Levels array is unreadable or has invalid bounds"; return std::nullopt; }
    PickupProbeResult result;
    result.levels = static_cast<std::size_t>(levels->count);
    std::vector<std::uint64_t> levelPointers(result.levels);
    if (!levelPointers.empty() && memory.read(levels->data, MutableBytes{reinterpret_cast<std::uint8_t*>(levelPointers.data()), levelPointers.size() * sizeof(levelPointers[0])}) != 0) { error = "PS4 Levels entries became unreadable"; return std::nullopt; }
    std::unordered_map<std::uint64_t, bool> classCache;
    std::unordered_map<std::uint64_t, DefinitionInfo> definitionCache;
    std::unordered_set<std::uint64_t> seen;
    std::size_t budget = actorLimit;
    std::size_t remainingLevels = levelPointers.size();
    for (const std::uint64_t level : levelPointers) {
        if (!budget) { result.truncated = true; break; }
        const std::size_t perLevelLimit = std::max<std::size_t>(1, (budget + remainingLevels - 1) / remainingLevels);
        --remainingLevels;
        if (!validPointer(level)) { ++result.unreadableActors; continue; }
        const auto array = read<RemoteArray>(memory, level + Offsets::LevelActors);
        if (!array || !validArray(*array, 65536, 131072)) { ++result.unreadableActors; continue; }
        const std::size_t rawCount = std::min<std::size_t>(static_cast<std::size_t>(array->count), 8192);
        const std::size_t count = std::min({rawCount, perLevelLimit, budget});
        if (count < static_cast<std::size_t>(array->count)) result.truncated = true;
        std::vector<std::uint64_t> rawActors(rawCount);
        if (!rawActors.empty() && memory.read(array->data, MutableBytes{reinterpret_cast<std::uint8_t*>(rawActors.data()), rawActors.size() * sizeof(rawActors[0])}) != 0) { ++result.unreadableActors; continue; }
        std::vector<std::uint64_t> actors;
        actors.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            const std::size_t first = index * rawCount / count;
            const std::size_t last = (index + 1) * rawCount / count;
            actors.push_back(rawActors[first + samplePhase % (last - first)]);
        }
        budget -= actors.size();
        inspectActors(memory, names, actors, result, classCache, definitionCache, seen, metadata ? &metadata->confirmedClasses_ : nullptr, metadata ? &metadata->confirmedDefinitions_ : nullptr);
        const auto confirmed = read<RemoteArray>(memory, level + Offsets::LevelActors);
        if (!confirmed || confirmed->data != array->data) { error = "PS4 actor array storage changed during pickup probe"; return std::nullopt; }
        if (confirmed->count != array->count || confirmed->capacity != array->capacity) result.arrayDrifted = true;
    }
    const auto confirmedLevels = read<RemoteArray>(memory, world.world + Offsets::WorldLevels);
    if (!confirmedLevels || confirmedLevels->data != levels->data) { error = "PS4 Levels storage changed during pickup probe"; return std::nullopt; }
    if (confirmedLevels->count != levels->count || confirmedLevels->capacity != levels->capacity) result.arrayDrifted = true;
    if (metadata && !result.arrayDrifted) {
        for (const auto& entry : classCache) {
            if (metadata->confirmedClasses_.size() >= MaximumCachedPickupClasses) break;
            if (entry.second) metadata->confirmedClasses_.insert(entry.first);
        }
        for (const auto& entry : definitionCache) {
            if (metadata->confirmedDefinitions_.size() >= MaximumCachedDefinitions) break;
            if (entry.second.complete) metadata->confirmedDefinitions_.emplace(entry.first, entry.second);
        }
    }
    return result;
}

}
