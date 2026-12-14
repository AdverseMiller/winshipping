#pragma once

#include "memory/ProcessMemory.hpp"
#include "overlay/Projection.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace Winshipping::Ps4::Agent {

std::optional<std::vector<Overlay::Vector3>> otherPlayerPositions(ProcessMemory& memory, const WorldProbe& world, std::uint64_t localPawn);
bool playerNearChest(const std::vector<Overlay::Vector3>& players, const Overlay::Vector3& chest, double distanceMeters);

}
