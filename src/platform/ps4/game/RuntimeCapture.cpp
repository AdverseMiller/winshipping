#include "platform/ps4/game/RuntimeCapture.hpp"

#include "platform/ps4/game/RuntimeItems.hpp"
#include "platform/ps4/game/RuntimeActorMarkers.hpp"
#include "platform/ps4/game/PlayerBoxSelection.hpp"
#include "platform/ps4/game/RuntimePresenterRegistration.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/PickupPreview.hpp"
#include "platform/ps4/PickupProbe.hpp"
#include "platform/ps4/PlayerPreview.hpp"
#include "platform/ps4/PlayerProbe.hpp"

#include <chrono>
#include <optional>
#include <utility>

namespace Winshipping::Ps4::Game {

bool captureRuntimeScene(ProcessMemory& memory, const TargetIdentity& target, OverlayViewport viewport, const MenuSettings& settings, RuntimePickupCache& pickupCache, RuntimeActorCache& actorCache, RuntimeScene& scene, std::string& error, ActorMarkerReadiness actorReadiness, ExecutableGuardCadence* cadence, PickupProjectionCache* projectionCache, RuntimeWorkerTelemetry* telemetry, const CaptureTargetVerifier* verifier) {
    if (!validRuntimeViewport(viewport)) { error = "invalid runtime viewport"; return false; }
    std::optional<PlayerProbeResult> players;
    if (settings.boxes) {
        players = probePlayers(memory, target.world, error, !settings.ignoreIsABot);
        if (!players) return false;
    }
    const bool captureActors = runtimeActorMarkersRequested(settings, actorReadiness);
    std::optional<CameraSnapshot> camera;
    if (settings.boxes || settings.itemOverlayEnabled || (settings.aimEnabled && settings.aimFovCircle) || captureActors) {
        camera = probeCamera(memory, target.world, error);
        if (!camera) return false;
    }
    pickupCache.resetForWorld(target.world.world, target.world.gameState);
    if (projectionCache) projectionCache->resetForWorld(target.world.world, target.world.gameState);
    RuntimeScene next;
    if (camera) next.cameraFovDegrees = camera->view.fov;
    if (settings.boxes) {
        const auto preview = projectPlayerPreview(memory, *players, *camera, viewport);
        next.boxes = selectRuntimePlayerBoxes(*players, preview, camera->localPawn, settings.ignoreTeams, settings.ignoreIsABot);
    }
    if (settings.itemOverlayEnabled) {
        const auto now = RuntimePickupCache::Clock::now();
        if (pickupCache.sampleDue(now)) {
            const auto probeStart = RuntimePickupCache::Clock::now();
            const auto pickups = probePickups(memory, target.imageBase, target.world, error, 128, pickupCache.samplePhase(), &pickupCache.metadata());
            const auto probeCompleted = RuntimePickupCache::Clock::now();
            if (telemetry) {
                telemetry->pickupProbeNsLast = std::chrono::duration_cast<std::chrono::nanoseconds>(probeCompleted - probeStart).count();
                if (telemetry->pickupProbeNsLast > telemetry->pickupProbeNsPeak) telemetry->pickupProbeNsPeak = telemetry->pickupProbeNsLast;
                if (!pickups) ++telemetry->failedPickupProbes;
            }
            if (pickups) {
                if (projectionCache) projectionCache->seedFromProbe(*pickups, probeCompleted);
                pickupCache.ingest(*pickups, probeCompleted);
            }
            else { pickupCache.sampleFailed(probeCompleted); error.clear(); }
        }
        const auto projectionNow = RuntimePickupCache::Clock::now();
        const auto& retained = pickupCache.snapshot(projectionNow);
        const auto preview = projectionCache ? projectionCache->project(memory, retained, *camera, viewport, projectionNow, settings.itemKeywords, settings.itemKeywordTracers) : projectPickupPreview(memory, retained, *camera, viewport, settings.itemKeywords, settings.itemKeywordTracers);
        next.items = filterRuntimeItems(preview.markers, settings, preview.weaponActors);
    } else if (projectionCache) projectionCache->clear();
    if (captureActors) {
        next.actors.emplace();
        captureRuntimeActorMarkers(memory, target.imageBase, target.world, *camera, viewport, settings, actorCache, *next.actors, actorReadiness);
    } else actorCache.clear();
    if (verifier && verifier->verify) {
        if (!verifier->verify(verifier->context, memory, target, error)) return false;
    } else if (!targetStillCurrent(memory, target, error, cadence)) return false;
    scene = std::move(next);
    return true;
}

}
