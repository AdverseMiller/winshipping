#pragma once

#include "Unreal.hpp"
#include "items/ItemKeywordWhitelist.hpp"
#include "memory/ProcessMemory.hpp"
#include "platform/OverlayBackend.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/PickupProbe.hpp"

#include <cstddef>
#include <cstdint>
#include <chrono>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Winshipping::Ps4 {

struct PickupPreviewResult {
    std::vector<Unreal::ItemMarker> markers;
    std::unordered_set<std::uint64_t> weaponActors;
    std::size_t staleSkipped{};
    std::size_t attachedSkipped{};
    std::size_t invalidPositionSkipped{};
    std::size_t projectionSkipped{};
    std::size_t offscreenSkipped{};
};

class PickupProjectionCache {
  public:
    using Clock = std::chrono::steady_clock;

    void resetForWorld(std::uint64_t world, std::uint64_t gameState);
    void clear();
    void seedFromProbe(const PickupProbeResult& pickups, Clock::time_point now);
    PickupPreviewResult project(ProcessMemory& memory, const PickupProbeResult& pickups, const CameraSnapshot& camera, OverlayViewport viewport, Clock::time_point now, const Items::ItemKeywords& keywords = {}, bool keywordTracers = false);

  private:
    struct Position {
        std::uint64_t root{};
        std::uint64_t definition{};
        Overlay::Vector3 location{};
        Clock::time_point checkedAt{};
    };

    std::uint64_t world_{};
    std::uint64_t gameState_{};
    std::size_t nextValidationIndex_{};
    Clock::time_point nextPrune_{};
    std::unordered_map<std::uint64_t, Position> positions_;
};

PickupPreviewResult projectPickupPreview(ProcessMemory& memory, const PickupProbeResult& pickups, const CameraSnapshot& camera, OverlayViewport viewport, const Items::ItemKeywords& keywords = {}, bool keywordTracers = false);

}
