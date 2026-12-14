#pragma once

#include "platform/ps4/ActorProbe.hpp"
#include "platform/ps4/agent/CannonTarget.hpp"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Winshipping::Ps4::Agent {

struct CachedChestCandidate {
    std::uint64_t actor{};
    std::uint64_t type{};
    std::uint64_t root{};
    Overlay::Vector3 position{};
    std::uint64_t observedScan{};
    bool rare{};
};

struct RetiredChestCandidate {
    std::uint64_t world{};
    std::uint64_t actor{};
    std::uint64_t type{};
    std::uint64_t root{};
    Overlay::Vector3 position{};
};

class ChestCandidateCache {
  public:
    static constexpr std::uint64_t MaximumAgeScans = 100;

    void begin(std::uint64_t world) {
        if (world_ != world) { world_ = world; scan_ = 0; candidates_.clear(); retired_.clear(); }
        ++scan_;
        for (auto candidate = candidates_.begin(); candidate != candidates_.end();) {
            if (scan_ - candidate->second.observedScan > MaximumAgeScans) candidate = candidates_.erase(candidate);
            else ++candidate;
        }
    }

    void clear() { world_ = 0; scan_ = 0; candidates_.clear(); retired_.clear(); }

    void retire(RetiredChestCandidate chest) {
        if (!chest.actor || world_ != chest.world) return;
        const auto candidate = candidates_.find(chest.actor);
        if (candidate != candidates_.end() && candidate->second.type == chest.type) chest.root = candidate->second.root;
        candidates_.erase(chest.actor);
        for (auto& prior : retired_) {
            if (prior.actor == chest.actor && prior.type == chest.type && prior.root == chest.root) { prior = chest; return; }
        }
        retired_.push_back(chest);
    }

    void observe(const ActorProbeEntry& actor) {
        if (actor.kind != ActorKind::Chest || actor.searched || actor.buried || !actor.unattached || !actor.relativePosition || !actor.rareChest || !actor.root) { candidates_.erase(actor.actor); return; }
        if (retiredCandidate(actor.actor, actor.type, actor.root, *actor.relativePosition)) { candidates_.erase(actor.actor); return; }
        candidates_[actor.actor] = {actor.actor, actor.type, actor.root, *actor.relativePosition, scan_, *actor.rareChest};
    }

    void invalidate(std::uint64_t actor) { candidates_.erase(actor); }

    std::vector<CachedChestCandidate> ordered(Overlay::Vector3 origin, std::uint64_t skipChest, bool avoidRareChests, std::uint64_t preferredChest) const {
        constexpr double MaxDistanceSquared = 25000.0 * 25000.0;
        std::vector<CachedChestCandidate> choices;
        choices.reserve(candidates_.size());
        for (const auto& entry : candidates_) {
            const auto& candidate = entry.second;
            if (candidate.actor == skipChest || (avoidRareChests && candidate.rare) || distanceSquared(origin, candidate.position) > MaxDistanceSquared || retiredCandidate(candidate.actor, candidate.type, candidate.root, candidate.position)) continue;
            choices.push_back(candidate);
        }
        std::sort(choices.begin(), choices.end(), [origin, preferredChest](const CachedChestCandidate& left, const CachedChestCandidate& right) {
            if ((left.actor == preferredChest) != (right.actor == preferredChest)) return left.actor == preferredChest;
            const double leftDistance = distanceSquared(origin, left.position);
            const double rightDistance = distanceSquared(origin, right.position);
            return leftDistance == rightDistance ? left.actor < right.actor : leftDistance < rightDistance;
        });
        return choices;
    }

    std::size_t size() const { return candidates_.size(); }
    std::size_t retiredSize() const { return retired_.size(); }

  private:
    bool retiredCandidate(std::uint64_t actor, std::uint64_t type, std::uint64_t root, Overlay::Vector3 position) const {
        constexpr double NearbySquared = 75.0 * 75.0;
        for (const auto& retired : retired_) {
            if (retired.actor == actor && retired.type == type && (!retired.root || retired.root == root)) return true;
            if (distanceSquared(retired.position, position) <= NearbySquared) return true;
        }
        return false;
    }

    std::uint64_t world_{};
    std::uint64_t scan_{};
    std::unordered_map<std::uint64_t, CachedChestCandidate> candidates_;
    std::vector<RetiredChestCandidate> retired_;
};

}
