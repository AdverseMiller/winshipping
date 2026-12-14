#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace Winshipping::World {

enum class VehicleType : std::uint8_t {
    Dagwood,
    SimpleCar,
    Antelope,
    Doghouse,
    Ferret,
    Goat,
    Jackal,
    Motorcycle,
    Dirtbike,
    Sportbike,
    Motorboat,
    Helicopter,
    Tank,
    Nevada,
    Baller,
    MountedTurret,
    Spaghetti,
    Octopus,
    CloverDog,
    CabbageIgloo,
    Jethro,
    ExitCraft,
    RacingCar,
    Other,
    Count
};

constexpr std::size_t VehicleTypeCount = static_cast<std::size_t>(VehicleType::Count);
using VehicleTypeMask = std::array<bool, VehicleTypeCount>;

struct VehicleTypeDefinition {
    std::string_view key;
};

enum class VehicleCategory : std::uint8_t {
    Cars,
    Motorcycles,
    Motorboats,
    Helicopters,
    Planes,
    UFOs,
    Ballers,
    Hoverboards,
    Quadcrashers,
    Tanks,
    Turrets,
    Other,
    Count
};

constexpr std::size_t VehicleCategoryCount = static_cast<std::size_t>(VehicleCategory::Count);

const std::array<VehicleTypeDefinition, VehicleTypeCount>& vehicleTypeDefinitions();
const std::array<std::string_view, VehicleCategoryCount>& vehicleCategoryLabels();
VehicleCategory vehicleCategoryForType(VehicleType type);
bool vehicleCategoryEnabled(const VehicleTypeMask& enabled, VehicleCategory category);
void setVehicleCategoryEnabled(VehicleTypeMask& enabled, VehicleCategory category, bool value);
void normalizeVehicleCategories(VehicleTypeMask& enabled);
std::optional<VehicleType> vehicleTypeForClassName(std::string_view className);
VehicleTypeMask allVehicleTypes();

}
