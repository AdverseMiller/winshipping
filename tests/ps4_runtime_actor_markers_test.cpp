#include "platform/ps4/game/RuntimeActorMarkers.hpp"

#include <cassert>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

MenuSettings::MenuSettings() = default;

namespace {

struct Counts {
    unsigned probes{};
    unsigned previews{};
    unsigned draws{};
    bool failProbe{};
    bool driftProbe{};
} counts;

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t, MutableBytes) override { assert(false); return -1; }
    int write(std::uint64_t, ConstBytes) override { assert(false); return -1; }
};

}

namespace Winshipping::Ps4 {

std::optional<ActorProbeResult> probeActors(ProcessMemory&, std::uint64_t, const WorldProbe&, std::string&, std::size_t actorLimit, bool includeOrdinaryChests, std::size_t sampleOffset) {
    ++counts.probes;
    assert(actorLimit == 256);
    assert(!includeOrdinaryChests);
    assert(sampleOffset == (counts.probes == 4 ? 0U : static_cast<std::size_t>(counts.probes - 1) * 977));
    if (counts.failProbe) return std::nullopt;
    ActorProbeResult result;
    result.arrayDrifted = counts.driftProbe;
    result.actors.push_back(ActorProbeEntry{});
    return result;
}

ActorPreviewResult projectActorPreview(ProcessMemory&, const ActorProbeResult&, const CameraSnapshot&, OverlayViewport) {
    ++counts.previews;
    ActorPreviewResult result;
    result.markers.push_back(ActorPreviewMarker{});
    return result;
}

}

namespace Winshipping::Ps4::Game {

ActorMarkerDrawResult drawActorPreviewMarkers(Vancar::Ui::UiDrawList& draw, const ActorProbeResult&, const ActorPreviewResult&, const MenuSettings&, OverlayViewport, ActorMarkerReadiness readiness) {
    ++counts.draws;
    assert(readiness.chests);
    draw.addFilledRectangle(100, 100, 8, 8, 0xFFFFFFFFU);
    return {1, 0, 0, 0};
}

}

int main() {
    FixtureMemory memory;
    Winshipping::Ps4::Game::RuntimeActorCache cache;
    Winshipping::Ps4::WorldProbe world{};
    world.world = 0x100000;
    world.gameState = 0x200000;
    Winshipping::Ps4::CameraSnapshot camera{};
    MenuSettings settings;
    Vancar::Ui::UiDrawList draw;
    const OverlayViewport viewport{1920, 1080};
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, {});
    assert(counts.probes == 0 && counts.previews == 0 && counts.draws == 0 && draw.empty());

    settings.chestIndicators = true;
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, {});
    assert(counts.probes == 0 && counts.previews == 0 && counts.draws == 0 && draw.empty());

    const Winshipping::Ps4::Game::ActorMarkerReadiness ready{true, false, false, false};
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, ready);
    assert(counts.probes == 1 && counts.previews == 1 && counts.draws == 1 && draw.commands().size() == 1);
    draw.clear();
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, ready);
    assert(counts.probes == 1 && counts.previews == 2 && counts.draws == 2 && draw.commands().size() == 1);

    counts.failProbe = true;
    cache.invalidate(Winshipping::Ps4::Game::RuntimeActorCache::Clock::now() - std::chrono::seconds(1));
    draw.clear();
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, ready);
    assert(counts.probes == 2 && counts.previews == 2 && counts.draws == 2 && draw.empty());

    counts.failProbe = false;
    counts.driftProbe = true;
    cache.invalidate(Winshipping::Ps4::Game::RuntimeActorCache::Clock::now() - std::chrono::seconds(1));
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, ready);
    assert(counts.probes == 3 && counts.previews == 3 && counts.draws == 3 && draw.commands().size() == 1);

    counts.driftProbe = false;
    world.world = 0x300000;
    draw.clear();
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, ready);
    assert(counts.probes == 4 && counts.previews == 4 && counts.draws == 4 && draw.commands().size() == 1);
    settings.chestIndicators = false;
    draw.clear();
    Winshipping::Ps4::Game::captureRuntimeActorMarkers(memory, 0x400000, world, camera, viewport, settings, cache, draw, ready);
    assert(!cache.snapshot(Winshipping::Ps4::Game::RuntimeActorCache::Clock::now()) && draw.empty());
}
