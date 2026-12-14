#include "platform/ps4/game/RuntimeActorMarkers.hpp"

#include "platform/ps4/ActorPreview.hpp"
#include "platform/ps4/ActorProbe.hpp"

#include <string>
#include <utility>

namespace Winshipping::Ps4::Game {

void captureRuntimeActorMarkers(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const CameraSnapshot& camera, OverlayViewport viewport, const MenuSettings& settings, RuntimeActorCache& cache, Vancar::Ui::UiDrawList& draw, ActorMarkerReadiness readiness) {
    cache.resetForWorld(world.world, world.gameState);
    if (!runtimeActorMarkersRequested(settings, readiness)) { cache.clear(); return; }
    const auto now = RuntimeActorCache::Clock::now();
    if (cache.sampleDue(now)) {
        std::string error;
        auto actors = probeActors(memory, imageBase, world, error, settings.nearbyChestInteractDebug || settings.vehicleInteractDebug ? 1024 : 256, settings.nearbyChestInteractDebug, cache.nextSampleOffset());
        if (actors) { cache.ingest(std::move(*actors), RuntimeActorCache::Clock::now()); cache.refreshVehicles(memory); }
        else cache.invalidate(now);
    }
    const ActorProbeResult* actors = cache.snapshot(RuntimeActorCache::Clock::now());
    if (!actors) return;
    const ActorPreviewResult preview = projectActorPreview(memory, *actors, camera, viewport);
    drawActorPreviewMarkers(draw, *actors, preview, settings, viewport, readiness);
}

}
