#include "platform/ps4/game/ActorMarkers.hpp"

#include "chests/ChestCard.hpp"
#include "math/Finite.hpp"
#include "ui/WorldObjectOverlay.hpp"
#include "world/VehicleTypes.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Winshipping::Ps4::Game {
namespace {

constexpr std::size_t MaximumPerKind = 128;

bool validDistance(double value) { return Math::isFinite(value) && value >= 0.0 && value < 100000.0; }

bool visiblePoint(const ActorPreviewMarker& marker, OverlayViewport viewport) { return marker.x >= 0 && marker.y >= 0 && static_cast<std::uint32_t>(marker.x) < viewport.width && static_cast<std::uint32_t>(marker.y) < viewport.height; }

}

ActorMarkerDrawResult drawActorPreviewMarkers(Vancar::Ui::UiDrawList& draw, const ActorProbeResult& actors, const ActorPreviewResult& preview, const MenuSettings& settings, OverlayViewport viewport, ActorMarkerReadiness readiness) {
    ActorMarkerDrawResult result;
    if (!viewport || viewport.width > 8192 || viewport.height > 8192 || (!readiness.chests && !readiness.llamas && !readiness.vendingMachines && !readiness.vehicles)) return result;
    std::unordered_map<std::uint64_t, const ActorProbeEntry*> verified;
    verified.reserve(actors.actors.size());
    for (const ActorProbeEntry& actor : actors.actors) {
        if (actor.actor && actor.unattached && actor.relativePosition) verified.emplace(actor.actor, &actor);
    }
    std::unordered_set<std::uint64_t> seen;
    std::vector<Chests::LootChestMarker> chestCards;
    std::vector<Unreal::WorldObjectMarker> worldCards;
    std::optional<Unreal::WorldObjectMarker> nearestVehicle;
    for (const ActorPreviewMarker& marker : preview.markers) {
        if (!marker.actor || !visiblePoint(marker, viewport) || !validDistance(marker.distanceMeters)) continue;
        const auto found = verified.find(marker.actor);
        if (found == verified.end()) continue;
        const ActorProbeEntry& actor = *found->second;
        if (actor.kind != marker.kind || actor.className != marker.className || !seen.insert(marker.actor).second) continue;
        switch (marker.kind) {
            case ActorKind::Chest:
                if (!readiness.chests || !settings.chestIndicators || actor.searched || actor.buried || !actor.rareChest || !Math::isFinite(settings.chestMaxDistanceMeters) || settings.chestMaxDistanceMeters <= 0.0 || marker.distanceMeters > settings.chestMaxDistanceMeters) break;
                if (viewport.width < 40 || viewport.height < 50 || marker.x < 20 || static_cast<std::uint32_t>(marker.x) > viewport.width - 20 || marker.y < 38 || static_cast<std::uint32_t>(marker.y) > viewport.height - 12) break;
                chestCards.push_back(Chests::LootChestMarker{marker.actor, marker.x, marker.y, *actor.rareChest, marker.distanceMeters});
                break;
            case ActorKind::Llama:
                if (!readiness.llamas || !settings.llamaMarkers || !actors.llamaClassValidated || !actor.llamaSpawnOffset || result.llamas >= MaximumPerKind) break;
                draw.addLlamaMarker(marker.x, marker.y);
                ++result.llamas;
                break;
            case ActorKind::VendingMachine:
                if (!readiness.vendingMachines || !settings.vendingMachines || settings.vendingMinimumRarity || !Math::isFinite(settings.vendingMaxDistanceMeters) || marker.distanceMeters > settings.vendingMaxDistanceMeters || result.vendingMachines >= MaximumPerKind) break;
                worldCards.push_back(Unreal::WorldObjectMarker{marker.actor, Unreal::WorldObjectKind::VendingMachine, std::nullopt, marker.distanceMeters, marker.x, marker.y, World::VehicleType::Other});
                ++result.vendingMachines;
                break;
            case ActorKind::Vehicle: {
                if (!readiness.vehicles || !settings.closestVehicle || actor.occupied) break;
                const auto type = actor.vehicleType;
                const std::size_t index = static_cast<std::size_t>(type);
                if (index >= settings.vehicleTypesEnabled.size() || !settings.vehicleTypesEnabled[index]) break;
                if (!nearestVehicle || marker.distanceMeters < nearestVehicle->distanceMeters || (marker.distanceMeters == nearestVehicle->distanceMeters && marker.actor < nearestVehicle->actor)) nearestVehicle = Unreal::WorldObjectMarker{marker.actor, Unreal::WorldObjectKind::Vehicle, std::nullopt, marker.distanceMeters, marker.x, marker.y, type};
                break;
            }
        }
    }
    std::sort(chestCards.begin(), chestCards.end(), [](const auto& left, const auto& right) { return left.distanceMeters < right.distanceMeters; });
    if (chestCards.size() > MaximumPerKind) chestCards.resize(MaximumPerKind);
    Chests::drawChestCards(draw, chestCards);
    result.chests = chestCards.size();
    if (nearestVehicle) { worldCards.push_back(*nearestVehicle); result.vehicles = 1; }
    Ui::drawWorldObjectMarkers(draw, worldCards, viewport.width, viewport.height);
    return result;
}

}
