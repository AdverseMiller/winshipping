#pragma once

#include "Unreal.hpp"

#include <optional>
#include <vector>

namespace Winshipping::World {

struct SelectedObject {
    const Unreal::WorldObjectPosition* object{};
    double distanceMeters{};
};

bool occupiedFromVehicleFlags(std::optional<std::uint8_t> flags);
std::vector<SelectedObject> select(const std::vector<Unreal::WorldObjectPosition>& objects, double cameraX, double cameraY, double cameraZ, bool vendingEnabled, std::optional<Unreal::ItemRarity> vendingMinimumRarity, double vendingMaxDistanceMeters, bool closestVehicleEnabled, const VehicleTypeMask& vehicleTypesEnabled);

}
