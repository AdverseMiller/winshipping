#pragma once

#include "Unreal.hpp"

#include <optional>
#include <string_view>

namespace Winshipping::Items {

bool parseMinimumRarity(std::string_view name, std::optional<Unreal::ItemRarity>& result);
std::string_view minimumRarityName(std::optional<Unreal::ItemRarity> rarity);
std::string_view minimumRarityLabel(std::optional<Unreal::ItemRarity> rarity);
std::optional<Unreal::ItemRarity> nextMinimumRarity(std::optional<Unreal::ItemRarity> rarity);
std::optional<Unreal::ItemRarity> previousMinimumRarity(std::optional<Unreal::ItemRarity> rarity);
bool meetsMinimumRarity(std::optional<Unreal::ItemRarity> actual, std::optional<Unreal::ItemRarity> minimum);
bool meetsLootRarityFilter(std::optional<Unreal::ItemRarity> actual, std::optional<Unreal::ItemRarity> minimum, bool excludeSelectedRarityWeapons, bool isWeapon);

}
