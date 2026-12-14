#pragma once

#include "Unreal.hpp"

#include <cstdint>
#include <iosfwd>
#include <vector>

namespace Winshipping::World {

std::vector<Unreal::WorldObjectPosition> scan(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t world, std::ostream* probe = nullptr);
void refreshVehicleOccupancy(ProcessMemory& memory, std::vector<Unreal::WorldObjectPosition>& objects);

}
