#pragma once

#include "app/MenuSettings.hpp"
#include "memory/ProcessMemory.hpp"
#include "platform/OverlayBackend.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "platform/ps4/game/ActorMarkers.hpp"
#include "platform/ps4/game/RuntimeActorCache.hpp"
#include "ui/UiDrawList.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Game {

inline bool runtimeActorMarkersRequested(const MenuSettings& settings, ActorMarkerReadiness readiness) {
    return settings.nearbyChestInteractDebug || settings.vehicleInteractDebug || (settings.chestIndicators && readiness.chests) || (settings.llamaMarkers && readiness.llamas) || (settings.vendingMachines && !settings.vendingMinimumRarity && readiness.vendingMachines) || (settings.closestVehicle && readiness.vehicles);
}

void captureRuntimeActorMarkers(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const CameraSnapshot& camera, OverlayViewport viewport, const MenuSettings& settings, RuntimeActorCache& cache, Vancar::Ui::UiDrawList& draw, ActorMarkerReadiness readiness);

}
