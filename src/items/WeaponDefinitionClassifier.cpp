#include "items/WeaponDefinitionClassifier.hpp"

#include "Offsets.hpp"
#include "memory/ProcessMemory.hpp"

#include <unordered_set>
#include <vector>

namespace Winshipping::Items {
namespace {

constexpr std::uint8_t WeaponItemType = 20;
constexpr std::uint8_t WeaponMeleeItemType = 21;
constexpr std::uint8_t WeaponRangedItemType = 22;
constexpr std::uint8_t WeaponHarvestItemType = 23;

bool plausible(std::uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x0000800000000000ULL && (pointer & 7) == 0; }

template <typename T>
std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    if (memory.read(address, MutableBytes(reinterpret_cast<char*>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

bool verifyClass(ProcessMemory& memory, std::uint64_t classAddress) {
    const auto defaultObject = read<std::uint64_t>(memory, classAddress + Offsets::ClassDefaultObject);
    const auto defaultClass = defaultObject && plausible(*defaultObject) ? read<std::uint64_t>(memory, *defaultObject + Offsets::ObjectClass) : std::nullopt;
    return defaultClass && *defaultClass == classAddress;
}

}

bool WeaponDefinitionClassifier::initialize(ProcessMemory& memory, std::uint64_t imageBase) {
    if (imageBase_ == imageBase && weaponClass_ && worldItemClass_) return true;
    reset();
    if (!plausible(imageBase)) return false;
    const std::uint64_t weaponClass = imageBase + Offsets::WeaponItemDefinitionClassRva;
    const std::uint64_t worldItemClass = imageBase + Offsets::WorldItemDefinitionClassRva;
    const auto parent = read<std::uint64_t>(memory, weaponClass + Offsets::StructSuper);
    if (!parent || *parent != worldItemClass || !verifyClass(memory, weaponClass) || !verifyClass(memory, worldItemClass)) return false;
    imageBase_ = imageBase;
    weaponClass_ = weaponClass;
    worldItemClass_ = worldItemClass;
    return true;
}

std::optional<bool> WeaponDefinitionClassifier::classify(ProcessMemory& memory, std::uint64_t definition) {
    if (!weaponClass_ || !plausible(definition)) return std::nullopt;
    const auto itemClass = read<std::uint64_t>(memory, definition + Offsets::ObjectClass);
    if (!itemClass || !plausible(*itemClass)) return std::nullopt;
    std::vector<std::uint64_t> ancestry;
    std::unordered_set<std::uint64_t> visited;
    std::uint64_t current = *itemClass;
    for (unsigned depth = 0; depth < 48 && plausible(current) && visited.insert(current).second; ++depth) {
        std::optional<bool> kind;
        if (current == weaponClass_) kind = true;
        else if (current == worldItemClass_) kind = false;
        else if (const auto found = classCache_.find(current); found != classCache_.end()) kind = found->second;
        if (kind.has_value()) {
            for (const std::uint64_t ancestor : ancestry) classCache_[ancestor] = *kind;
            if (!*kind) return false;
            // Shield potions and other consumables can inherit weapon classes, so require a weapon item type too.
            const auto itemType = read<std::uint8_t>(memory, definition + Offsets::ItemDefinitionItemType);
            if (!itemType) return std::nullopt;
            return *itemType == WeaponItemType || *itemType == WeaponMeleeItemType || *itemType == WeaponRangedItemType || *itemType == WeaponHarvestItemType;
        }
        ancestry.push_back(current);
        const auto parent = read<std::uint64_t>(memory, current + Offsets::StructSuper);
        if (!parent) return std::nullopt;
        current = *parent;
    }
    return std::nullopt;
}

void WeaponDefinitionClassifier::reset() {
    imageBase_ = 0;
    weaponClass_ = 0;
    worldItemClass_ = 0;
    classCache_.clear();
}

}
