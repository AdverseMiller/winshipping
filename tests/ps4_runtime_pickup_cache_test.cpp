#include "platform/ps4/game/RuntimePickupCache.hpp"

#include <cassert>
#include <chrono>

int main() {
    using Winshipping::Ps4::Game::RuntimePickupCache;
    RuntimePickupCache cache;
    const auto now = RuntimePickupCache::Clock::now();
    cache.resetForWorld(0x10000, 0x20000);
    assert(cache.sampleDue(now) && cache.samplePhase() == 0);
    Winshipping::Ps4::PickupProbeResult sample;
    sample.pickups.push_back({0x30000, 0x40000, 0x50000, "Shield Potion", Unreal::ItemRarity::Rare, std::nullopt, true, false});
    cache.ingest(sample, now);
    assert(cache.size() == 1 && cache.samplePhase() == 1 && !cache.sampleDue(now + std::chrono::milliseconds(249)) && cache.sampleDue(now + std::chrono::milliseconds(250)));
    const auto& first = cache.snapshot(now);
    const auto* firstEntry = first.pickups.data();
    assert(first.pickups.size() == 1 && firstEntry->name == "Shield Potion");
    assert(cache.snapshot(now + std::chrono::milliseconds(100)).pickups.data() == firstEntry);
    cache.sampleFailed(now + std::chrono::milliseconds(250));
    assert(!cache.sampleDue(now + std::chrono::milliseconds(499)) && cache.sampleDue(now + std::chrono::milliseconds(500)));
    assert(cache.snapshot(now + std::chrono::seconds(2)).pickups.size() == 1);
    cache.sampleFailed(now + std::chrono::milliseconds(2500));
    assert(cache.snapshot(now + std::chrono::milliseconds(2999)).pickups.size() == 1);
    assert(cache.snapshot(now + std::chrono::milliseconds(3001)).pickups.empty());
    sample.pickups.clear();
    cache.ingest(sample, now + std::chrono::seconds(5));
    assert(cache.snapshot(now + std::chrono::seconds(20)).pickups.empty());
    assert(cache.snapshot(now + std::chrono::seconds(31)).pickups.empty());
    sample.pickups.push_back({0x60000, 0x70000, 0x80000, "Pistol", Unreal::ItemRarity::Common, std::nullopt, true, true});
    cache.ingest(sample, now + std::chrono::seconds(32));
    assert(cache.snapshot(now + std::chrono::seconds(32)).pickups.front().name == "Pistol");
    cache.resetForWorld(0x90000, 0xA0000);
    assert(cache.size() == 0 && cache.samplePhase() == 0 && cache.sampleDue(now));
}
