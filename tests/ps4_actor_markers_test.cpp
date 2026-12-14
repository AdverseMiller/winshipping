#include "platform/ps4/game/ActorMarkers.hpp"

#include "world/VehicleTypes.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>

namespace {

using Winshipping::Ps4::ActorKind;
using Winshipping::Ps4::ActorPreviewMarker;
using Winshipping::Ps4::ActorProbeEntry;

ActorProbeEntry actor(std::uint64_t address, ActorKind kind, const char* className) {
    ActorProbeEntry entry;
    entry.actor = address;
    entry.kind = kind;
    entry.className = className;
    entry.unattached = true;
    entry.relativePosition = Winshipping::Overlay::Vector3{100.0, 200.0, 300.0};
    return entry;
}

}

int main() {
    Winshipping::Ps4::ActorProbeResult actors;
    actors.llamaClassValidated = true;
    auto ordinary = actor(1, ActorKind::Chest, "Tiered_Chest_01_C");
    ordinary.rareChest = false;
    actors.actors.push_back(ordinary);
    auto rare = actor(2, ActorKind::Chest, "AlwaysSpawn_RareChest_C");
    rare.rareChest = true;
    actors.actors.push_back(rare);
    auto buried = actor(3, ActorKind::Chest, "B_Athena_BuriedChest_Sand_C");
    buried.rareChest = false;
    buried.buried = true;
    actors.actors.push_back(buried);
    auto llama = actor(4, ActorKind::Llama, "BP_Llama_C");
    llama.llamaSpawnOffset = 75.0f;
    actors.actors.push_back(llama);
    actors.actors.push_back(actor(5, ActorKind::VendingMachine, "B_Athena_VendingMachine_C"));
    auto occupied = actor(6, ActorKind::Vehicle, "FortDagwoodVehicle");
    occupied.vehicleType = Winshipping::World::VehicleType::Dagwood;
    occupied.occupied = true;
    actors.actors.push_back(occupied);
    auto firstVehicle = actor(7, ActorKind::Vehicle, "BP_Car_C");
    firstVehicle.vehicleType = Winshipping::World::VehicleType::Dagwood;
    actors.actors.push_back(firstVehicle);
    auto secondVehicle = actor(8, ActorKind::Vehicle, "BP_Car_C");
    secondVehicle.vehicleType = Winshipping::World::VehicleType::Dagwood;
    actors.actors.push_back(secondVehicle);
    Winshipping::Ps4::ActorPreviewResult preview;
    preview.markers = {{1, ActorKind::Chest, "Tiered_Chest_01_C", 100, 100, 20.0}, {2, ActorKind::Chest, "AlwaysSpawn_RareChest_C", 120, 100, 25.0}, {3, ActorKind::Chest, "B_Athena_BuriedChest_Sand_C", 140, 100, 20.0}, {4, ActorKind::Llama, "BP_Llama_C", 200, 100, 30.0}, {5, ActorKind::VendingMachine, "B_Athena_VendingMachine_C", 300, 100, 40.0}, {6, ActorKind::Vehicle, "FortDagwoodVehicle", 350, 100, 10.0}, {7, ActorKind::Vehicle, "BP_Car_C", 400, 100, 60.0}, {8, ActorKind::Vehicle, "BP_Car_C", 450, 100, 70.0}};
    MenuSettings settings;
    settings.chestIndicators = true;
    settings.llamaMarkers = true;
    settings.vendingMachines = true;
    settings.closestVehicle = true;
    Vancar::Ui::UiDrawList draw;
    const OverlayViewport viewport{1280, 720};
    const auto unvalidated = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport);
    assert(!unvalidated.chests && !unvalidated.llamas && !unvalidated.vendingMachines && !unvalidated.vehicles && draw.empty());
    draw.clear();
    const auto chestsOnly = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, {true, false, false, false});
    assert(chestsOnly.chests == 2 && !chestsOnly.llamas && !chestsOnly.vendingMachines && !chestsOnly.vehicles);
    draw.clear();
    const auto llamasOnly = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, {false, true, false, false});
    assert(!llamasOnly.chests && llamasOnly.llamas == 1 && !llamasOnly.vendingMachines && !llamasOnly.vehicles);
    draw.clear();
    const auto vendingOnly = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, {false, false, true, false});
    assert(!vendingOnly.chests && !vendingOnly.llamas && vendingOnly.vendingMachines == 1 && !vendingOnly.vehicles);
    draw.clear();
    const auto vehiclesOnly = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, {false, false, false, true});
    assert(!vehiclesOnly.chests && !vehiclesOnly.llamas && !vehiclesOnly.vendingMachines && vehiclesOnly.vehicles == 1);
    assert(std::any_of(draw.commands().begin(), draw.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::RoundedRectangle && command.x == 398 && command.y == 98 && command.width == 5 && command.height == 5; }));
    assert(std::none_of(draw.commands().begin(), draw.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::RoundedRectangle && command.x == 348 && command.y == 98 && command.width == 5 && command.height == 5; }));
    draw.clear();
    const Winshipping::Ps4::Game::ActorMarkerReadiness readiness{true, true, true, true};
    const auto shown = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, readiness);
    assert(shown.chests == 2 && shown.llamas == 1 && shown.vendingMachines == 1 && shown.vehicles == 1);
    assert(std::count_if(draw.commands().begin(), draw.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::LlamaMarker; }) == 1);
    settings.vendingMinimumRarity = Unreal::ItemRarity::Rare;
    settings.chestMaxDistanceMeters = 22.0;
    Winshipping::World::setVehicleCategoryEnabled(settings.vehicleTypesEnabled, Winshipping::World::VehicleCategory::Cars, false);
    draw.clear();
    const auto filtered = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, readiness);
    assert(filtered.chests == 1 && filtered.llamas == 1 && !filtered.vendingMachines && !filtered.vehicles);
    preview.markers[0].className = "Unrelated_C";
    actors.llamaClassValidated = false;
    draw.clear();
    const auto rejected = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, readiness);
    assert(!rejected.chests && !rejected.llamas && !rejected.vendingMachines && !rejected.vehicles);
    actors.arrayDrifted = true;
    settings.vendingMinimumRarity.reset();
    draw.clear();
    const auto drifted = Winshipping::Ps4::Game::drawActorPreviewMarkers(draw, actors, preview, settings, viewport, readiness);
    assert(!drifted.chests && !drifted.llamas && drifted.vendingMachines == 1 && !drifted.vehicles && !draw.empty());
}
