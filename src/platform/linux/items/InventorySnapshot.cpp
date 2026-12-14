#include "platform/linux/items/InventorySnapshot.hpp"

#include "Offsets.hpp"
#include "Unreal.hpp"
#include "memory/ProcessMemory.hpp"
#include "names/UnrealNamePool.hpp"

#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace Winshipping::Platform::Linux::Items {
namespace {

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

struct InstancedStruct {
    std::uint64_t type{};
    std::uint64_t value{};
};

bool plausible(std::uint64_t address) { return address >= 0x10000 && address < 0x0000800000000000ULL && (address & 7) == 0; }

template <typename T>
std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    if (memory.read(address, MutableBytes(reinterpret_cast<char*>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

std::optional<Unreal::ItemRarity> definitionRarity(ProcessMemory& memory, Winshipping::Names::UnrealNamePool& names, std::uint64_t definition, std::uint64_t& rarityType) {
    const auto components = read<RemoteArray>(memory, definition + Offsets::ItemDefinitionDataList);
    if (!components || components->count < 1 || components->count > 64 || components->capacity < components->count || !plausible(components->data)) return std::nullopt;
    std::vector<InstancedStruct> entries(static_cast<std::size_t>(components->count));
    if (memory.read(components->data, MutableBytes(reinterpret_cast<char*>(entries.data()), entries.size() * sizeof(entries[0]))) != 0) return std::nullopt;
    for (const auto& entry : entries) {
        if (!plausible(entry.type) || !plausible(entry.value)) continue;
        if (rarityType && entry.type != rarityType) continue;
        if (!rarityType) {
            const auto encoded = read<std::uint32_t>(memory, entry.type + Offsets::ObjectName);
            if (!encoded || names.resolve(*encoded) != std::optional<std::string>("FortItemComponentData_Rarity")) continue;
            rarityType = entry.type;
        }
        const auto value = read<std::uint8_t>(memory, entry.value);
        if (value && *value <= static_cast<std::uint8_t>(Unreal::ItemRarity::Unattainable)) return static_cast<Unreal::ItemRarity>(*value);
    }
    return std::nullopt;
}

}

std::optional<std::vector<Winshipping::Items::OwnedItem>> readOwnedItems(ProcessMemory& memory, std::uint64_t imageBase, const Unreal::ActorSnapshot& snapshot) {
    if (!plausible(imageBase) || !plausible(snapshot.localController) || !plausible(snapshot.localPawn)) return std::nullopt;
    const auto inventory = read<std::uint64_t>(memory, snapshot.localController + Offsets::PlayerControllerWorldInventory);
    if (!inventory || !plausible(*inventory)) return std::nullopt;
    const auto inventoryClass = read<std::uint64_t>(memory, *inventory + Offsets::ObjectClass);
    if (!inventoryClass || *inventoryClass != imageBase + Offsets::FortInventoryClassRva) return std::nullopt;
    const auto definitions = read<RemoteArray>(memory, *inventory + Offsets::FortInventoryItemDefinitions);
    if (!definitions || definitions->count < 0 || definitions->count > 64 || definitions->capacity < definitions->count) return std::nullopt;
    if (!definitions->count) return std::vector<Winshipping::Items::OwnedItem>{};
    if (!plausible(definitions->data)) return std::nullopt;
    std::vector<std::uint64_t> pointers(static_cast<std::size_t>(definitions->count));
    if (memory.read(definitions->data, MutableBytes(reinterpret_cast<char*>(pointers.data()), pointers.size() * sizeof(pointers[0]))) != 0) return std::nullopt;
    Winshipping::Names::UnrealNamePool names(memory, imageBase);
    if (!names.valid()) return std::nullopt;
    std::vector<Winshipping::Items::OwnedItem> owned;
    std::unordered_set<std::uint64_t> visited;
    std::uint64_t rarityType{};
    for (const auto definition : pointers) {
        if (!plausible(definition) || !visited.insert(definition).second) continue;
        const auto name = Unreal::itemDefinitionName(memory, definition);
        const auto rarity = definitionRarity(memory, names, definition, rarityType);
        if (name && rarity) owned.push_back(Winshipping::Items::OwnedItem{*name, *rarity});
    }
    return owned;
}

}
