#pragma once

#include "items/InventoryFilter.hpp"

#include <cstdint>
#include <optional>
#include <vector>

class ProcessMemory;
namespace Unreal { struct ActorSnapshot; }

namespace Winshipping::Platform::Linux::Items {

std::optional<std::vector<Winshipping::Items::OwnedItem>> readOwnedItems(ProcessMemory& memory, std::uint64_t imageBase, const Unreal::ActorSnapshot& snapshot);

}
