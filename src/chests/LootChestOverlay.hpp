#pragma once

#include "chests/BuriedChestScanner.hpp"
#include "chests/ChestCard.hpp"

#include <cstdint>
#include <vector>

class ProcessMemory;
namespace Unreal { struct ActorSnapshot; }

namespace Winshipping::Chests {

std::vector<LootChestMarker> projectLootChests(ProcessMemory& memory, const Unreal::ActorSnapshot& snapshot, const std::vector<LootChest>& chests, double maxDistanceMeters, bool rareOnly, std::uint16_t screenWidth, std::uint16_t screenHeight);
void drawLootChests(Vancar::Ui::UiDrawList& draw, const std::vector<LootChestMarker>& markers);

}
