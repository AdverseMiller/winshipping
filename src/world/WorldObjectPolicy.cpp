#include "world/WorldObjectPolicy.hpp"

#include "math/Finite.hpp"

#include <cmath>
#include <limits>

namespace Winshipping::World {

bool occupiedFromVehicleFlags(std::optional<std::uint8_t> flags) {
    // AFortAthenaVehicle::bHasDriver and bHasPassengers (43.00 SDK, byte 0x86A).
    constexpr std::uint8_t occupiedMask = (1U << 6) | (1U << 7);
    return !flags || (*flags & occupiedMask) != 0;
}

std::vector<SelectedObject> select(const std::vector<Unreal::WorldObjectPosition>& objects, double cameraX, double cameraY, double cameraZ, bool vendingEnabled, std::optional<Unreal::ItemRarity> vendingMinimumRarity, double vendingMaxDistanceMeters, bool closestVehicleEnabled, const VehicleTypeMask& vehicleTypesEnabled) {
    std::vector<SelectedObject> selected;
    if (!Math::isFinite(cameraX) || !Math::isFinite(cameraY) || !Math::isFinite(cameraZ) || !Math::isFinite(vendingMaxDistanceMeters) || vendingMaxDistanceMeters < 0.0) return selected;
    const Unreal::WorldObjectPosition* nearestVehicle = nullptr;
    double nearestVehicleDistance = std::numeric_limits<double>::max();
    for (const auto& object : objects) {
        const double dx = object.x - cameraX;
        const double dy = object.y - cameraY;
        const double dz = object.z - cameraZ;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0;
        if (!Math::isFinite(distance)) continue;
        if (object.kind == Unreal::WorldObjectKind::Vehicle) {
            const std::size_t type = static_cast<std::size_t>(object.vehicleType);
            if (closestVehicleEnabled && type < vehicleTypesEnabled.size() && vehicleTypesEnabled[type] && !object.occupied && distance < nearestVehicleDistance) { nearestVehicle = &object; nearestVehicleDistance = distance; }
            continue;
        }
        if (!vendingEnabled || distance > vendingMaxDistanceMeters || (vendingMinimumRarity && object.rarity && *object.rarity < *vendingMinimumRarity)) continue;
        selected.push_back({&object, distance});
    }
    if (nearestVehicle) selected.push_back({nearestVehicle, nearestVehicleDistance});
    return selected;
}

}
