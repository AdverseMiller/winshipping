#include "platform/ps4/game/RuntimeCapture.hpp"

#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/PickupPreview.hpp"
#include "platform/ps4/PickupProbe.hpp"
#include "platform/ps4/PlayerPreview.hpp"
#include "platform/ps4/PlayerProbe.hpp"

#include <cassert>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

MenuSettings::MenuSettings() = default;

namespace {

struct ProbeCounts {
    unsigned players{};
    unsigned cameras{};
    unsigned pickups{};
    unsigned projections{};
    unsigned actorCaptures{};
    unsigned targetChecks{};
    bool playersAvailable{true};
    bool cameraAvailable{true};
    bool pickupsAvailable{true};
    bool targetCurrent{true};
    bool readBotFlags{};
} counts;

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t, MutableBytes) override { assert(false); return -1; }
    int write(std::uint64_t, ConstBytes) override { assert(false); return -1; }
};

}

namespace Winshipping::Ps4 {

std::optional<PlayerProbeResult> probePlayers(ProcessMemory&, const WorldProbe&, std::string&, bool readBotFlags) {
    ++counts.players;
    counts.readBotFlags = readBotFlags;
    if (!counts.playersAvailable) return std::nullopt;
    return PlayerProbeResult{};
}

std::optional<CameraSnapshot> probeCamera(ProcessMemory&, const WorldProbe&, std::string&) {
    ++counts.cameras;
    if (!counts.cameraAvailable) return std::nullopt;
    CameraSnapshot camera{};
    camera.view.fov = 90.0;
    return camera;
}

PlayerPreviewResult projectPlayerPreview(ProcessMemory&, const PlayerProbeResult&, const CameraSnapshot&, OverlayViewport) {
    ++counts.projections;
    PlayerPreviewResult preview;
    preview.boxes.push_back(PreviewBox{Unreal::PlayerBox{1, 10, 20, 30, 40, false}, 2});
    return preview;
}

std::optional<PickupProbeResult> probePickups(ProcessMemory&, std::uint64_t, const WorldProbe&, std::string&, std::size_t, std::size_t, PickupMetadataCache*) {
    ++counts.pickups;
    if (!counts.pickupsAvailable) return std::nullopt;
    PickupProbeResult result;
    result.pickups.push_back({0x30000, 0x40000, 0x50000, "Shield Potion", Unreal::ItemRarity::Rare, std::nullopt, true, false});
    return result;
}

PickupPreviewResult projectPickupPreview(ProcessMemory&, const PickupProbeResult& pickups, const CameraSnapshot&, OverlayViewport, const Items::ItemKeywords&, bool) {
    PickupPreviewResult result;
    if (!pickups.pickups.empty()) result.markers.push_back(Unreal::ItemMarker{"Shield Potion", Unreal::ItemRarity::Rare, 10.0, 100, 100, pickups.pickups.front().actor, false, false});
    return result;
}

void PickupProjectionCache::clear() { world_ = 0; gameState_ = 0; nextValidationIndex_ = 0; nextPrune_ = {}; positions_.clear(); }
void PickupProjectionCache::resetForWorld(std::uint64_t world, std::uint64_t gameState) { if (world_ == world && gameState_ == gameState) return; clear(); world_ = world; gameState_ = gameState; }
void PickupProjectionCache::seedFromProbe(const PickupProbeResult&, Clock::time_point) {}
PickupPreviewResult PickupProjectionCache::project(ProcessMemory&, const PickupProbeResult&, const CameraSnapshot&, OverlayViewport, Clock::time_point, const Items::ItemKeywords&, bool) { return {}; }

}

namespace Winshipping::Ps4::Game {

bool targetStillCurrent(ProcessMemory&, const TargetIdentity&, std::string&, ExecutableGuardCadence*) { ++counts.targetChecks; return counts.targetCurrent; }

std::vector<Unreal::ItemMarker> filterRuntimeItems(const std::vector<Unreal::ItemMarker>& markers, const MenuSettings&, const std::unordered_set<std::uint64_t>&) { return markers; }

void captureRuntimeActorMarkers(ProcessMemory&, std::uint64_t, const WorldProbe&, const CameraSnapshot&, OverlayViewport, const MenuSettings&, RuntimeActorCache&, Vancar::Ui::UiDrawList& draw, ActorMarkerReadiness readiness) {
    ++counts.actorCaptures;
    if (readiness.chests) draw.addFilledRectangle(100, 100, 8, 8, 0xFFFFFFFFU);
}

}

int main() {
    FixtureMemory memory;
    Winshipping::Ps4::Game::TargetIdentity target{};
    target.world.world = 0x100000;
    target.world.gameState = 0x200000;
    Winshipping::Ps4::Game::RuntimePickupCache cache;
    Winshipping::Ps4::Game::RuntimeActorCache actorCache;
    Winshipping::Ps4::Game::RuntimeScene scene;
    MenuSettings settings;
    std::string error;

    settings.boxes = false;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error));
    assert(counts.players == 0 && counts.cameras == 0 && counts.pickups == 0 && counts.projections == 0 && counts.actorCaptures == 0 && counts.targetChecks == 1 && scene.boxes.empty() && !scene.actors && scene.cameraFovDegrees == 0.0);

    counts = {};
    counts.cameraAvailable = false;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error));
    assert(counts.cameras == 0 && counts.targetChecks == 1);

    counts = {};
    settings.aimEnabled = true;
    settings.aimFovCircle = true;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error));
    assert(counts.cameras == 1 && scene.cameraFovDegrees == 90.0);
    counts = {};
    counts.cameraAvailable = false;
    assert(!Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error));
    assert(counts.cameras == 1 && counts.targetChecks == 0);
    settings.aimFovCircle = false;
    settings.aimEnabled = false;

    counts = {};
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error, {true, false, false, false}));
    assert(counts.cameras == 0 && counts.actorCaptures == 0 && !scene.actors);

    counts = {};
    settings.chestIndicators = true;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error, {true, false, false, false}));
    assert(counts.players == 0 && counts.cameras == 1 && counts.actorCaptures == 1 && counts.targetChecks == 1 && scene.actors);
    const auto actorSampleTime = Winshipping::Ps4::Game::RuntimeActorCache::Clock::now();
    actorCache.ingest(Winshipping::Ps4::ActorProbeResult{}, actorSampleTime);
    assert(actorCache.snapshot(actorSampleTime));
    settings.chestIndicators = false;
    counts = {};
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error, {true, false, false, false}));
    assert(counts.cameras == 0 && !actorCache.snapshot(Winshipping::Ps4::Game::RuntimeActorCache::Clock::now()));

    counts = {};
    settings.itemOverlayEnabled = true;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error));
    assert(counts.players == 0 && counts.cameras == 1 && counts.pickups == 1 && counts.projections == 0 && counts.targetChecks == 1 && scene.boxes.empty());

    cache.sampleFailed(Winshipping::Ps4::Game::RuntimePickupCache::Clock::now() - std::chrono::seconds(1));
    counts = {};
    counts.pickupsAvailable = false;
    settings.boxes = true;
    Winshipping::Ps4::Game::RuntimeWorkerTelemetry telemetry;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1280, 720}, settings, cache, actorCache, scene, error, {}, nullptr, nullptr, &telemetry));
    assert(counts.pickups == 1 && counts.targetChecks == 1 && scene.boxes.size() == 1 && scene.items.size() == 1 && scene.items.front().name == "Shield Potion");
    assert(telemetry.failedPickupProbes == 1 && error.empty());

    counts = {};
    settings.itemOverlayEnabled = false;
    settings.boxes = true;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1920, 1080}, settings, cache, actorCache, scene, error));
    assert(counts.players == 1 && counts.cameras == 1 && counts.projections == 1 && counts.targetChecks == 1 && scene.boxes.size() == 1 && scene.boxes.front().actor == 1);
    assert(!counts.readBotFlags);

    counts = {};
    settings.ignoreIsABot = false;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1920, 1080}, settings, cache, actorCache, scene, error));
    assert(counts.players == 1 && counts.readBotFlags && counts.targetChecks == 1 && scene.boxes.size() == 1);

    counts = {};
    settings.chestIndicators = true;
    assert(Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1920, 1080}, settings, cache, actorCache, scene, error, {true, false, false, false}));
    assert(counts.actorCaptures == 1 && counts.targetChecks == 1 && scene.actors && scene.actors->commands().size() == 1);
    settings.chestIndicators = false;

    counts = {};
    counts.targetCurrent = false;
    const auto priorBoxes = scene.boxes;
    assert(!Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1920, 1080}, settings, cache, actorCache, scene, error));
    assert(counts.targetChecks == 1 && scene.boxes.size() == priorBoxes.size() && scene.boxes.front().actor == priorBoxes.front().actor);

    counts = {};
    counts.playersAvailable = false;
    assert(!Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {1920, 1080}, settings, cache, actorCache, scene, error));
    assert(counts.players == 1 && counts.cameras == 0 && counts.projections == 0);

    counts = {};
    assert(!Winshipping::Ps4::Game::captureRuntimeScene(memory, target, {0, 720}, settings, cache, actorCache, scene, error));
    assert(error == "invalid runtime viewport" && counts.players == 0 && counts.cameras == 0);
}
