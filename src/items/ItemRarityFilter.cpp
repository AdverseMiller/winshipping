#include "items/ItemRarityFilter.hpp"

#include <array>

namespace Winshipping::Items {
namespace {

constexpr std::array<std::string_view, 8> Names{"common", "uncommon", "rare", "epic", "legendary", "mythic", "transcendent", "unattainable"};
constexpr std::array<std::string_view, 8> Labels{"COMMON", "UNCOMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC", "TRANSCENDENT", "UNATTAINABLE"};

}

bool parseMinimumRarity(std::string_view name, std::optional<Unreal::ItemRarity>& result) {
    if (name == "all") {
        result.reset();
        return true;
    }
    for (std::size_t index = 0; index < Names.size(); ++index) {
        if (name != Names[index]) continue;
        result = static_cast<Unreal::ItemRarity>(index);
        return true;
    }
    return false;
}

std::string_view minimumRarityName(std::optional<Unreal::ItemRarity> rarity) {
    if (!rarity) return "all";
    const std::size_t index = static_cast<std::size_t>(*rarity);
    return index < Names.size() ? Names[index] : "all";
}

std::string_view minimumRarityLabel(std::optional<Unreal::ItemRarity> rarity) {
    if (!rarity) return "ALL";
    const std::size_t index = static_cast<std::size_t>(*rarity);
    return index < Labels.size() ? Labels[index] : "ALL";
}

std::optional<Unreal::ItemRarity> nextMinimumRarity(std::optional<Unreal::ItemRarity> rarity) {
    if (!rarity) return Unreal::ItemRarity::Common;
    const std::size_t next = static_cast<std::size_t>(*rarity) + 1;
    if (next >= Names.size()) return std::nullopt;
    return static_cast<Unreal::ItemRarity>(next);
}

std::optional<Unreal::ItemRarity> previousMinimumRarity(std::optional<Unreal::ItemRarity> rarity) {
    if (!rarity) return Unreal::ItemRarity::Unattainable;
    const std::size_t index = static_cast<std::size_t>(*rarity);
    if (index == 0) return std::nullopt;
    return static_cast<Unreal::ItemRarity>(index - 1);
}

bool meetsMinimumRarity(std::optional<Unreal::ItemRarity> actual, std::optional<Unreal::ItemRarity> minimum) {
    return !minimum || (actual && static_cast<unsigned>(*actual) >= static_cast<unsigned>(*minimum));
}

bool meetsLootRarityFilter(std::optional<Unreal::ItemRarity> actual, std::optional<Unreal::ItemRarity> minimum, bool excludeSelectedRarityWeapons, bool isWeapon) {
    if (!meetsMinimumRarity(actual, minimum)) return false;
    return !(excludeSelectedRarityWeapons && isWeapon && actual && minimum && *actual == *minimum);
}

}
