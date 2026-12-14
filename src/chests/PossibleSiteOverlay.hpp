#pragma once

#include "chests/BuriedChestScanner.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

class ProcessMemory;
namespace Unreal { struct ActorSnapshot; }
namespace Vancar::Ui { class UiDrawList; }

namespace Winshipping::Chests {

std::size_t drawPossibleSites(Vancar::Ui::UiDrawList& drawList, ProcessMemory& memory, const Unreal::ActorSnapshot& snapshot, const std::vector<PossibleSite>& sites, std::uint16_t screenWidth, std::uint16_t screenHeight);

}
