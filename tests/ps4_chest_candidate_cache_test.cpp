#include "platform/ps4/agent/ChestCandidateCache.hpp"

#include <cassert>

using namespace Winshipping::Ps4;
using namespace Winshipping::Ps4::Agent;

namespace {

ActorProbeEntry chest(std::uint64_t actor, double x, bool rare = false) {
    ActorProbeEntry entry{};
    entry.actor = actor;
    entry.type = 0x10000;
    entry.root = actor + 0x100;
    entry.kind = ActorKind::Chest;
    entry.relativePosition = Winshipping::Overlay::Vector3{x, 0.0, 0.0};
    entry.rareChest = rare;
    entry.unattached = true;
    return entry;
}

}

int main() {
    ChestCandidateCache cache;
    cache.begin(0x10000);
    cache.observe(chest(0x20000, 3000.0));
    cache.observe(chest(0x30000, 1000.0));
    cache.observe(chest(0x40000, 2000.0, true));
    auto choices = cache.ordered({0.0, 0.0, 0.0}, 0, false, 0x20000);
    assert(choices.size() == 3 && choices[0].actor == 0x20000);
    cache.invalidate(0x20000);
    choices = cache.ordered({0.0, 0.0, 0.0}, 0, false, 0x20000);
    assert(choices.size() == 2 && choices[0].actor == 0x30000);
    choices = cache.ordered({0.0, 0.0, 0.0}, 0x30000, true, 0);
    assert(choices.empty());
    cache.begin(0x10000);
    cache.observe(chest(0x50000, 500.0));
    choices = cache.ordered({0.0, 0.0, 0.0}, 0, false, 0);
    assert(choices.size() == 3 && choices[0].actor == 0x50000);
    auto opened = chest(0x50000, 500.0);
    opened.searched = true;
    cache.observe(opened);
    choices = cache.ordered({0.0, 0.0, 0.0}, 0, false, 0);
    assert(choices.size() == 2 && choices[0].actor == 0x30000);
    for (unsigned scan = 0; scan < ChestCandidateCache::MaximumAgeScans + 1; ++scan) cache.begin(0x10000);
    assert(cache.size() == 0);
    cache.observe(chest(0x60000, 100.0));
    cache.begin(0x20000);
    assert(cache.size() == 0);
    cache.observe(chest(0x70000, 100.0));
    cache.retire({0x20000, 0x70000, 0x10000, 0x70100, {100.0, 0.0, 0.0}});
    cache.observe(chest(0x70000, 100.0));
    assert(cache.ordered({0.0, 0.0, 0.0}, 0, false, 0).empty());
    cache.observe(chest(0x80000, 140.0));
    assert(cache.ordered({0.0, 0.0, 0.0}, 0, false, 0).empty());
    auto replacement = chest(0x70000, 250.0);
    replacement.root = 0x70200;
    cache.observe(replacement);
    assert(cache.ordered({0.0, 0.0, 0.0}, 0, false, 0).size() == 1);
    cache.retire({0x10000, 0x70000, 0x10000, 0x70200, {250.0, 0.0, 0.0}});
    assert(cache.ordered({0.0, 0.0, 0.0}, 0, false, 0).size() == 1);
    cache.retire({0x20000, 0x70000, 0x10000, 0x70200, {250.0, 0.0, 0.0}});
    cache.begin(0x30000);
    cache.observe(replacement);
    assert(cache.ordered({0.0, 0.0, 0.0}, 0, false, 0).size() == 1);
}
