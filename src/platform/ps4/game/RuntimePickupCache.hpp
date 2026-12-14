#pragma once

#include "platform/ps4/PickupProbe.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace Winshipping::Ps4::Game {

class RuntimePickupCache {
  public:
    using Clock = std::chrono::steady_clock;

    void resetForWorld(std::uint64_t world, std::uint64_t gameState);
    void clear();
    bool sampleDue(Clock::time_point now) const { return now >= nextSample_; }
    std::size_t samplePhase() const { return samplePhase_; }
    void ingest(const PickupProbeResult& result, Clock::time_point now);
    void sampleFailed(Clock::time_point now);
    const PickupProbeResult& snapshot(Clock::time_point now);
    std::size_t size() const { return entries_.size(); }
    PickupMetadataCache& metadata() { return metadata_; }

  private:
    struct CachedPickup {
        PickupProbeEntry entry;
        Clock::time_point seen;
    };

    void prune(Clock::time_point now);

    std::uint64_t world_{};
    std::uint64_t gameState_{};
    std::size_t samplePhase_{};
    Clock::time_point nextSample_{};
    Clock::time_point lastSuccessfulSample_{};
    std::unordered_map<std::uint64_t, CachedPickup> entries_;
    PickupProbeResult snapshot_;
    bool snapshotDirty_{};
    PickupMetadataCache metadata_;
};

}
