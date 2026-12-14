#include "platform/ps4/game/RuntimePickupCache.hpp"

#include <algorithm>
#include <vector>

namespace Winshipping::Ps4::Game {
namespace {

constexpr std::size_t MaximumCachedPickups = 256;
constexpr auto PickupLifetime = std::chrono::seconds(30);
constexpr auto SampleInterval = std::chrono::milliseconds(250);
constexpr auto MaximumProbeFailureAge = std::chrono::seconds(3);

}

void RuntimePickupCache::clear() {
    world_ = 0;
    gameState_ = 0;
    samplePhase_ = 0;
    nextSample_ = {};
    lastSuccessfulSample_ = {};
    entries_.clear();
    snapshot_.pickups.clear();
    snapshotDirty_ = false;
    metadata_.clear();
}

void RuntimePickupCache::resetForWorld(std::uint64_t world, std::uint64_t gameState) {
    if (world_ == world && gameState_ == gameState) return;
    clear();
    world_ = world;
    gameState_ = gameState;
}

void RuntimePickupCache::prune(Clock::time_point now) {
    for (auto entry = entries_.begin(); entry != entries_.end();) {
        if (now - entry->second.seen > PickupLifetime) { entry = entries_.erase(entry); snapshotDirty_ = true; }
        else ++entry;
    }
}

void RuntimePickupCache::ingest(const PickupProbeResult& result, Clock::time_point now) {
    prune(now);
    for (const auto& pickup : result.pickups) {
        if (!pickup.actor) continue;
        entries_.insert_or_assign(pickup.actor, CachedPickup{pickup, now});
    }
    while (entries_.size() > MaximumCachedPickups) {
        const auto oldest = std::min_element(entries_.begin(), entries_.end(), [](const auto& left, const auto& right) { return left.second.seen < right.second.seen; });
        entries_.erase(oldest);
    }
    snapshotDirty_ = true;
    ++samplePhase_;
    nextSample_ = now + SampleInterval;
    lastSuccessfulSample_ = now;
}

void RuntimePickupCache::sampleFailed(Clock::time_point now) { nextSample_ = now + SampleInterval; }

const PickupProbeResult& RuntimePickupCache::snapshot(Clock::time_point now) {
    if (lastSuccessfulSample_ != Clock::time_point{} && now >= lastSuccessfulSample_ && now - lastSuccessfulSample_ > MaximumProbeFailureAge) {
        entries_.clear();
        snapshotDirty_ = true;
        lastSuccessfulSample_ = {};
    }
    prune(now);
    if (snapshotDirty_) {
        snapshot_.pickups.clear();
        snapshot_.pickups.reserve(entries_.size());
        for (const auto& entry : entries_) snapshot_.pickups.push_back(entry.second.entry);
        std::sort(snapshot_.pickups.begin(), snapshot_.pickups.end(), [](const auto& left, const auto& right) { return left.actor < right.actor; });
        snapshotDirty_ = false;
    }
    return snapshot_;
}

}
