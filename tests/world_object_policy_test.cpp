#include "world/WorldObjectPolicy.hpp"

#include <cassert>
#include <iostream>

int main() {
    using Unreal::ItemRarity;
    using Unreal::WorldObjectKind;
    using Winshipping::World::VehicleType;
    assert(Winshipping::World::occupiedFromVehicleFlags(std::nullopt));
    assert(!Winshipping::World::occupiedFromVehicleFlags(std::uint8_t{0}));
    assert(Winshipping::World::occupiedFromVehicleFlags(std::uint8_t{0x40}));
    assert(Winshipping::World::occupiedFromVehicleFlags(std::uint8_t{0x80}));
    assert(Winshipping::World::occupiedFromVehicleFlags(std::uint8_t{0xC0}));
    assert(!Winshipping::World::occupiedFromVehicleFlags(std::uint8_t{0x20}));
    const std::vector<Unreal::WorldObjectPosition> objects{
        {1, WorldObjectKind::VendingMachine, ItemRarity::Uncommon, 1000.0, 0.0, 0.0},
        {2, WorldObjectKind::VendingMachine, ItemRarity::Epic, 3000.0, 0.0, 0.0},
        {3, WorldObjectKind::VendingMachine, {}, 500.0, 0.0, 0.0},
        {4, WorldObjectKind::Vehicle, {}, 2000.0, 0.0, 0.0, false, VehicleType::Motorboat},
        {5, WorldObjectKind::Vehicle, {}, 100.0, 0.0, 0.0, false, VehicleType::Dagwood}
    };
    auto vehicleTypes = Winshipping::World::allVehicleTypes();
    assert(Winshipping::World::vehicleTypeForClassName("FortDagwoodVehicle") == VehicleType::Dagwood);
    assert(Winshipping::World::vehicleTypeForClassName("FortMeatballVehicle") == VehicleType::Motorboat);
    assert(!Winshipping::World::vehicleTypeForClassName("B_NewUnrecognizedVehicle_C"));
    assert(Winshipping::World::vehicleCategoryForType(VehicleType::Dagwood) == Winshipping::World::VehicleCategory::Cars);
    assert(Winshipping::World::vehicleCategoryForType(VehicleType::Antelope) == Winshipping::World::VehicleCategory::Quadcrashers);
    assert(Winshipping::World::vehicleCategoryForType(VehicleType::Jackal) == Winshipping::World::VehicleCategory::Hoverboards);
    assert(Winshipping::World::vehicleCategoryForType(VehicleType::Ferret) == Winshipping::World::VehicleCategory::Planes);
    assert(Winshipping::World::vehicleCategoryForType(VehicleType::Nevada) == Winshipping::World::VehicleCategory::UFOs);
    assert(Winshipping::World::vehicleCategoryForType(VehicleType::Octopus) == Winshipping::World::VehicleCategory::Ballers);
    const auto all = Winshipping::World::select(objects, 0.0, 0.0, 0.0, true, {}, 100.0, true, vehicleTypes);
    assert(all.size() == 4 && all.back().object->actor == 5 && all.back().distanceMeters == 1.0);
    const auto filtered = Winshipping::World::select(objects, 0.0, 0.0, 0.0, true, ItemRarity::Rare, 20.0, true, vehicleTypes);
    assert(filtered.size() == 2 && filtered.front().object->actor == 3 && filtered.back().object->actor == 5);
    const auto nearEpic = Winshipping::World::select(objects, 0.0, 0.0, 0.0, true, ItemRarity::Rare, 30.0, false, vehicleTypes);
    assert(nearEpic.size() == 2 && nearEpic.front().object->actor == 2 && nearEpic.back().object->actor == 3);
    const auto vehicleOnly = Winshipping::World::select(objects, 0.0, 0.0, 0.0, false, {}, 0.0, true, vehicleTypes);
    assert(vehicleOnly.size() == 1 && vehicleOnly.front().object->actor == 5);
    vehicleTypes[static_cast<std::size_t>(VehicleType::Dagwood)] = false;
    const auto whitelisted = Winshipping::World::select(objects, 0.0, 0.0, 0.0, false, {}, 0.0, true, vehicleTypes);
    assert(whitelisted.size() == 1 && whitelisted.front().object->actor == 4);
    vehicleTypes[static_cast<std::size_t>(VehicleType::Motorboat)] = false;
    assert(Winshipping::World::select(objects, 0.0, 0.0, 0.0, false, {}, 0.0, true, vehicleTypes).empty());
    const std::vector<Unreal::WorldObjectPosition> unknown{{6, WorldObjectKind::Vehicle, {}, 50.0, 0.0, 0.0, false, VehicleType::Other}};
    assert(Winshipping::World::select(unknown, 0.0, 0.0, 0.0, false, {}, 0.0, true, vehicleTypes).size() == 1);
    vehicleTypes[static_cast<std::size_t>(VehicleType::Other)] = false;
    assert(Winshipping::World::select(unknown, 0.0, 0.0, 0.0, false, {}, 0.0, true, vehicleTypes).empty());
    vehicleTypes = Winshipping::World::allVehicleTypes();
    auto occupied = objects;
    occupied.back().occupied = true;
    const auto nextAvailable = Winshipping::World::select(occupied, 0.0, 0.0, 0.0, false, {}, 0.0, true, vehicleTypes);
    assert(nextAvailable.size() == 1 && nextAvailable.front().object->actor == 4);
    occupied[3].occupied = true;
    assert(Winshipping::World::select(occupied, 0.0, 0.0, 0.0, false, {}, 0.0, true, vehicleTypes).empty());
    std::cout << "world object policy tests passed\n";
}
