#include "platform/ps4/game/RuntimeActorCache.hpp"

#include "platform/ps4/Offsets.hpp"

#include <algorithm>
#include <utility>

namespace Winshipping::Ps4::Game {
namespace {

constexpr auto SampleInterval = std::chrono::milliseconds(500);
constexpr auto MaximumSampleAge = std::chrono::seconds(2);
constexpr auto MaximumEntryAge = std::chrono::seconds(30);

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

}

void RuntimeActorCache::clear() {
    world_ = 0;
    gameState_ = 0;
    sampledAt_ = {};
    nextSample_ = {};
    sample_.reset();
    lastSeen_.clear();
    sampleOffset_ = 0;
}

void RuntimeActorCache::resetForWorld(std::uint64_t world, std::uint64_t gameState) {
    if (world_ == world && gameState_ == gameState) return;
    clear();
    world_ = world;
    gameState_ = gameState;
}

void RuntimeActorCache::ingest(ActorProbeResult result, Clock::time_point now) {
    sampledAt_ = now;
    nextSample_ = now + SampleInterval;
    for (const auto& actor : result.actors) lastSeen_[actor.actor] = now;
    if (!sample_) sample_ = std::move(result);
    else {
        std::unordered_map<std::uint64_t, std::size_t> indices;
        indices.reserve(sample_->actors.size());
        for (std::size_t index = 0; index < sample_->actors.size(); ++index) indices[sample_->actors[index].actor] = index;
        for (auto& actor : result.actors) {
            const auto found = indices.find(actor.actor);
            if (found == indices.end()) { indices[actor.actor] = sample_->actors.size(); sample_->actors.push_back(std::move(actor)); }
            else sample_->actors[found->second] = std::move(actor);
        }
        sample_->levels = result.levels;
        sample_->scannedActors = result.scannedActors;
        sample_->unreadableActors = result.unreadableActors;
        sample_->skippedState = result.skippedState;
        sample_->truncated = result.truncated;
        sample_->llamaClassValidated = result.llamaClassValidated;
        sample_->arrayDrifted = result.arrayDrifted;
    }
    if (sample_) {
        auto& actors = sample_->actors;
        actors.erase(std::remove_if(actors.begin(), actors.end(), [&](const ActorProbeEntry& actor) { const auto seen = lastSeen_.find(actor.actor); return seen == lastSeen_.end() || now - seen->second > MaximumEntryAge; }), actors.end());
    }
    for (auto it = lastSeen_.begin(); it != lastSeen_.end();) {
        if (now - it->second > MaximumEntryAge) it = lastSeen_.erase(it);
        else ++it;
    }
}

void RuntimeActorCache::refreshVehicles(ProcessMemory& memory) {
    if (!sample_) return;
    auto& actors = sample_->actors;
    actors.erase(std::remove_if(actors.begin(), actors.end(), [&](ActorProbeEntry& actor) {
        if (actor.kind != ActorKind::Vehicle) return false;
        std::uint64_t type{};
        std::uint64_t root{};
        std::uint8_t flags{};
        if (!read(memory, actor.actor + Offsets::ObjectClass, type) || type != actor.type || !read(memory, actor.actor + Offsets::ActorRootComponent, root) || root != actor.root || !read(memory, actor.actor + Offsets::AthenaVehicleOccupancyFlags, flags)) { lastSeen_.erase(actor.actor); return true; }
        actor.occupied = (flags & (Offsets::AthenaVehicleHasDriverMask | Offsets::AthenaVehicleHasPassengersMask)) != 0;
        return false;
    }), actors.end());
}

void RuntimeActorCache::invalidate(Clock::time_point now) {
    sampledAt_ = {};
    nextSample_ = now + SampleInterval;
    sample_.reset();
    lastSeen_.clear();
}

const ActorProbeResult* RuntimeActorCache::snapshot(Clock::time_point now) const {
    if (!sample_ || now < sampledAt_ || now - sampledAt_ > MaximumSampleAge) return nullptr;
    return &*sample_;
}

}
