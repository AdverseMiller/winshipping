#include "app/MenuSettings.hpp"

#include "world/VehicleTypes.hpp"

#include <cstddef>

MenuSettings::MenuSettings() {
    weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Sniper)] = 1.0;
    weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Shotgun)] = 9.0;
    vehicleTypesEnabled = Winshipping::World::allVehicleTypes();
}
