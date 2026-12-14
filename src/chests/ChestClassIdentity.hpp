#pragma once

#include <optional>
#include <string_view>

namespace Winshipping::Chests {

std::optional<bool> chestRarityFromName(std::string_view name);
bool isRareChestLootTierGroup(std::string_view name);
bool isSandSpawnerName(std::string_view name);

}
