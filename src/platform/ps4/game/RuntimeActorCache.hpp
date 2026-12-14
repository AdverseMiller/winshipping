#pragma once

#include "platform/ps4/ActorProbe.hpp"

#include <chrono>
#include <cstdint>
#include <optional>
#include <unordered_map>

namespace Winshipping::Ps4::Game {

class RuntimeActorCache {
  public:
    using Clock = std::chrono::steady_clock;

    void resetForWorld(std::uint64_t world, std::uint64_t gameState);
    void clear();
    bool sampleDue(Clock::time_point now) const { return now >= nextSample_; }
    void ingest(ActorProbeResult result, Clock::time_point now);
    void refreshVehicles(ProcessMemory& memory);
    void invalidate(Clock::time_point now);
    const ActorProbeResult* snapshot(Clock::time_point now) const;
    std::size_t nextSampleOffset() { const std::size_t result = sampleOffset_; sampleOffset_ += 977; return result; }

  private:
    std::uint64_t world_{};
    std::uint64_t gameState_{};
    Clock::time_point sampledAt_{};
    Clock::time_point nextSample_{};
    std::optional<ActorProbeResult> sample_;
    std::unordered_map<std::uint64_t, Clock::time_point> lastSeen_;
    std::size_t sampleOffset_{};
};

}
