#include "world/VehicleTypes.hpp"

namespace Winshipping::World {
namespace {

// Concrete Athena vehicle families in the saved 43.00 SDK. The 43.11 runtime ancestry is checked before assigning a type.
constexpr std::array<VehicleTypeDefinition, VehicleTypeCount> Definitions{{{"dagwood"}, {"simple_car"}, {"antelope"}, {"doghouse"}, {"ferret"}, {"goat"}, {"jackal"}, {"motorcycle"}, {"dirtbike"}, {"sportbike"}, {"motorboat"}, {"helicopter"}, {"tank"}, {"nevada"}, {"baller"}, {"mounted_turret"}, {"spaghetti"}, {"octopus"}, {"clover_dog"}, {"cabbage_igloo"}, {"jethro"}, {"exit_craft"}, {"racing_car"}, {"other"}}};

constexpr std::array<std::string_view, VehicleCategoryCount> CategoryLabels{{"Cars", "Motorcycles", "Motorboats", "Helicopters", "Planes & spacecraft", "UFOs", "Ballers", "Hoverboards", "Quadcrashers", "Tanks", "Turrets", "Other vehicles"}};

// Keep the SDK family keys for saved settings, but present gameplay categories to players.
constexpr std::array<VehicleCategory, VehicleTypeCount> Categories{{VehicleCategory::Cars, VehicleCategory::Cars, VehicleCategory::Quadcrashers, VehicleCategory::Other, VehicleCategory::Planes, VehicleCategory::Other, VehicleCategory::Hoverboards, VehicleCategory::Motorcycles, VehicleCategory::Motorcycles, VehicleCategory::Motorcycles, VehicleCategory::Motorboats, VehicleCategory::Helicopters, VehicleCategory::Tanks, VehicleCategory::UFOs, VehicleCategory::Ballers, VehicleCategory::Turrets, VehicleCategory::Other, VehicleCategory::Ballers, VehicleCategory::Other, VehicleCategory::Other, VehicleCategory::Planes, VehicleCategory::Planes, VehicleCategory::Cars, VehicleCategory::Other}};

struct ClassMatch {
    std::string_view className;
    VehicleType type;
};

constexpr std::array<ClassMatch, 25> ClassMatches{{
    {"FortDagwoodVehicle", VehicleType::Dagwood},
    {"FortAthenaSimpleCar", VehicleType::SimpleCar},
    {"FortAthenaAntelopeVehicle", VehicleType::Antelope},
    {"FortAthenaDoghouseVehicle", VehicleType::Doghouse},
    {"FortAthenaFerretVehicle", VehicleType::Ferret},
    {"FortAthenaGoatVehicle", VehicleType::Goat},
    {"FortAthenaJackalVehicle", VehicleType::Jackal},
    {"FortMotorcycleVehicle", VehicleType::Motorcycle},
    {"FortDirtbikeVehicle", VehicleType::Dirtbike},
    {"FortSportbikeVehicle", VehicleType::Sportbike},
    {"FortMeatballVehicle", VehicleType::Motorboat},
    {"FortHoagieVehicle", VehicleType::Helicopter},
    {"FortTankVehicle", VehicleType::Tank},
    {"FortNevadaVehicle", VehicleType::Nevada},
    {"FortSphericalVehicle", VehicleType::Baller},
    {"FortMountedTurret", VehicleType::MountedTurret},
    {"FortSpaghettiVehicle", VehicleType::Spaghetti},
    {"FortOctopusVehicle", VehicleType::Octopus},
    {"FortCloverDogVehicle", VehicleType::CloverDog},
    {"FortCabbageIglooVehicle", VehicleType::CabbageIgloo},
    {"FortAthenaExitCraft", VehicleType::ExitCraft},
    {"FortDelMarVehicle", VehicleType::RacingCar},
    {"DelMarVehicle", VehicleType::RacingCar},
    {"RockVehicle", VehicleType::RacingCar},
    {"FortAthenaJethroVehicle", VehicleType::Jethro}
}};

}

const std::array<VehicleTypeDefinition, VehicleTypeCount>& vehicleTypeDefinitions() { return Definitions; }

const std::array<std::string_view, VehicleCategoryCount>& vehicleCategoryLabels() { return CategoryLabels; }

VehicleCategory vehicleCategoryForType(VehicleType type) {
    const std::size_t index = static_cast<std::size_t>(type);
    return index < Categories.size() ? Categories[index] : VehicleCategory::Other;
}

bool vehicleCategoryEnabled(const VehicleTypeMask& enabled, VehicleCategory category) {
    for (std::size_t index = 0; index < Categories.size(); ++index) {
        if (Categories[index] == category && !enabled[index]) return false;
    }
    return true;
}

void setVehicleCategoryEnabled(VehicleTypeMask& enabled, VehicleCategory category, bool value) {
    for (std::size_t index = 0; index < Categories.size(); ++index) {
        if (Categories[index] == category) enabled[index] = value;
    }
}

void normalizeVehicleCategories(VehicleTypeMask& enabled) {
    for (std::size_t index = 0; index < VehicleCategoryCount; ++index) {
        const auto category = static_cast<VehicleCategory>(index);
        setVehicleCategoryEnabled(enabled, category, vehicleCategoryEnabled(enabled, category));
    }
}

std::optional<VehicleType> vehicleTypeForClassName(std::string_view className) {
    for (const ClassMatch& match : ClassMatches) {
        if (match.className == className) return match.type;
    }
    return std::nullopt;
}

VehicleTypeMask allVehicleTypes() {
    VehicleTypeMask enabled;
    enabled.fill(true);
    return enabled;
}

}
