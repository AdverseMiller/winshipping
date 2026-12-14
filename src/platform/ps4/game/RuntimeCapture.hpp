#pragma once

#include "Unreal.hpp"
#include "app/MenuSettings.hpp"
#include "memory/ProcessMemory.hpp"
#include "platform/OverlayBackend.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/game/ActorMarkers.hpp"
#include "platform/ps4/game/RuntimeActorCache.hpp"
#include "platform/ps4/game/RuntimePickupCache.hpp"
#include "platform/ps4/game/RuntimeWorkerTelemetry.hpp"
#include "platform/ps4/PickupPreview.hpp"
#include "ui/UiDrawList.hpp"

#include <string>
#include <optional>
#include <vector>

namespace Winshipping::Ps4::Game {

struct RuntimeScene {
    std::vector<Unreal::PlayerBox> boxes;
    std::vector<Unreal::ItemMarker> items;
    std::optional<Vancar::Ui::UiDrawList> actors;
    double cameraFovDegrees{};
};

struct CaptureTargetVerifier {
    void* context{};
    bool (*verify)(void*, ProcessMemory&, const TargetIdentity&, std::string&){};
};

bool captureRuntimeScene(ProcessMemory& memory, const TargetIdentity& target, OverlayViewport viewport, const MenuSettings& settings, RuntimePickupCache& pickupCache, RuntimeActorCache& actorCache, RuntimeScene& scene, std::string& error, ActorMarkerReadiness actorReadiness = {}, ExecutableGuardCadence* cadence = nullptr, PickupProjectionCache* projectionCache = nullptr, RuntimeWorkerTelemetry* telemetry = nullptr, const CaptureTargetVerifier* verifier = nullptr);

}
