#include "platform/ps4/display/ingame/GnmResourceOwner.hpp"

#include <array>

namespace Winshipping::Ps4::Ingame {
namespace {

class MutationEpoch final {
public:
    explicit MutationEpoch(std::atomic<std::uint64_t>& epoch) : epoch_(epoch) { epoch_.fetch_add(1u, std::memory_order_acq_rel); }
    ~MutationEpoch() { epoch_.fetch_add(1u, std::memory_order_release); }
    MutationEpoch(const MutationEpoch&) = delete;
    MutationEpoch& operator=(const MutationEpoch&) = delete;

private:
    std::atomic<std::uint64_t>& epoch_;
};

}

GnmResourceOwner::GnmResourceOwner(GnmMemoryOps memoryOps, GnmPublishOps publishOps) : pixels_(memoryOps), shader_(memoryOps), table_(memoryOps), fence_(memoryOps), commands_(memoryOps), policy_({&pixels_, &shader_, &table_, &fence_, &commands_}, publishOps) {}

bool GnmResourceOwner::anyActive() const { return pixels_.active() || shader_.active() || table_.active() || fence_.active() || commands_.active(); }

GnmMemoryError GnmResourceOwner::acquire(GnmPresenterMemorySizes sizes) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.load(std::memory_order_acquire) != State::Empty || anyActive()) return GnmMemoryError::AlreadyAllocated;
    std::array<GnmMemoryRequest, GnmPresenterMemoryCount> requests{};
    if (!makeGnmPresenterMemoryRequests(sizes, requests)) return GnmMemoryError::InvalidRequest;
    MutationEpoch mutation(sequence_);
    const std::array<GnmMemoryLease*, GnmPresenterMemoryCount> leases{{&pixels_, &shader_, &table_, &fence_, &commands_}};
    for (std::size_t index = 0; index < leases.size(); ++index) {
        const GnmMemoryError result = leases[index]->acquire(requests[index]);
        if (result == GnmMemoryError::None) continue;
        state_.store(State::Incomplete, std::memory_order_release);
        const GnmMemoryError cleanup = releaseUnsubmittedLocked();
        return cleanup == GnmMemoryError::None || cleanup == GnmMemoryError::NotAllocated ? result : GnmMemoryError::CleanupIncomplete;
    }
    state_.store(State::Ready, std::memory_order_release);
    return GnmMemoryError::None;
}

GnmMemoryError GnmResourceOwner::releaseUnsubmitted() {
    std::lock_guard<std::mutex> lock(mutex_);
    MutationEpoch mutation(sequence_);
    return releaseUnsubmittedLocked();
}

bool GnmResourceOwner::pinProcessLifetime() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.load(std::memory_order_acquire) != State::Ready || !anyActive()) return false;
    MutationEpoch mutation(sequence_);
    lifetimePinned_.store(true, std::memory_order_release);
    return true;
}

GnmMemoryError GnmResourceOwner::releaseUnsubmittedLocked() {
    if (lifetimePinned_.load(std::memory_order_acquire)) return GnmMemoryError::LifetimePinned;
    if (state_.load(std::memory_order_acquire) == State::Submitted) return GnmMemoryError::GpuWorkPending;
    if (!anyActive()) {
        state_.store(State::Empty, std::memory_order_release);
        attempted_ = {};
        return GnmMemoryError::NotAllocated;
    }
    const std::array<GnmMemoryLease*, GnmPresenterMemoryCount> leases{{&commands_, &fence_, &table_, &shader_, &pixels_}};
    GnmMemoryError failure = GnmMemoryError::None;
    for (GnmMemoryLease* lease : leases) {
        if (!lease->active()) continue;
        const GnmMemoryError result = lease->release(true);
        if (result != GnmMemoryError::None && failure == GnmMemoryError::None) failure = result;
    }
    state_.store(anyActive() ? State::Incomplete : State::Empty, std::memory_order_release);
    if (!anyActive()) attempted_ = {};
    return failure;
}

bool GnmResourceOwner::markSubmissionAttempted(const GnmPresenterResources& resources, const GnmPreparedPresent& prepared) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (resources.pixels != &pixels_ || resources.shader != &shader_ || resources.table != &table_ || resources.fence != &fence_ || resources.commands != &commands_ || !prepared.ticket.sequence || !prepared.ticket.generation || !prepared.packet.count || !prepared.frame.plan.plan.frameSequence) return false;
    GnmCompletionIdentity consistent = prepared.completionIdentity;
    consistent.ticket = prepared.ticket;
    consistent.packet = prepared.packet;
    consistent.frameSequence = prepared.frame.plan.plan.frameSequence;
    if (!sameGnmCompletionIdentity(consistent, prepared.completionIdentity)) return false;
    const std::array<std::uint64_t, 5> expected{{pixels_.view().gpuAddress, shader_.view().gpuAddress, table_.view().gpuAddress, fence_.view().gpuAddress, commands_.view().gpuAddress}};
    if (prepared.resourceAddresses != expected) return false;
    MutationEpoch mutation(sequence_);
    State ready = State::Ready;
    if (!state_.compare_exchange_strong(ready, State::Submitted, std::memory_order_acq_rel)) return false;
    attempted_ = prepared;
    everSubmitted_.store(true, std::memory_order_release);
    return true;
}

bool GnmResourceOwner::completeVerifiedTerminal(const GnmTerminalCompletionProof& proof, const GnmPresenterRetirementReceipt& receipt) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.load(std::memory_order_acquire) != State::Submitted || !proof.matches(attempted_.completionIdentity) || !receipt.matches(attempted_.completionIdentity) || !proof.matches(receipt.identity())) return false;
    MutationEpoch mutation(sequence_);
    attempted_ = {};
    state_.store(State::Ready, std::memory_order_release);
    return true;
}

bool GnmResourceOwner::completeAfterFlip(const NativeFlipCompletionCandidate& flip, const GnmPresenterRetirementReceipt& receipt) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.load(std::memory_order_acquire) != State::Submitted || !sameGnmCompletionIdentity(attempted_.completionIdentity, flip.identity) || !receipt.matches(attempted_.completionIdentity) || static_cast<std::uint64_t>(flip.flipArg) != attempted_.completionIdentity.flipArg || flip.handle != attempted_.completionIdentity.surface.handle || flip.registrationGeneration != attempted_.completionIdentity.surface.generation || flip.index != static_cast<std::int32_t>(attempted_.completionIdentity.surface.index) || !flip.eventSerial || !flip.submittedNs || flip.observedNs < flip.submittedNs) return false;
    MutationEpoch mutation(sequence_);
    attempted_ = {};
    state_.store(State::Ready, std::memory_order_release);
    return true;
}

bool GnmResourceOwner::ready() const { return state_.load(std::memory_order_acquire) == State::Ready; }

bool GnmResourceOwner::firstUseEligible() const { return ready() && !everSubmitted_.load(std::memory_order_acquire); }

bool GnmResourceOwner::submitted() const { return state_.load(std::memory_order_acquire) == State::Submitted; }

bool GnmResourceOwner::processLifetimePinned() const noexcept { return lifetimePinned_.load(std::memory_order_acquire); }

std::uint64_t GnmResourceOwner::sequence() const noexcept { return sequence_.load(std::memory_order_acquire); }

GnmPresenterResources GnmResourceOwner::resources() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ready()) return {};
    return {&pixels_, &shader_, &table_, &fence_, &commands_};
}

GnmMemoryView GnmResourceOwner::submittedFence(const GnmCompletionIdentity& identity) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_.load(std::memory_order_acquire) == State::Submitted && sameGnmCompletionIdentity(attempted_.completionIdentity, identity) ? fence_.view() : GnmMemoryView{};
}

GnmPresenterWriteOps GnmResourceOwner::writeOps() { return ready() ? GnmPresenterWriteOps{this, publishCallback} : GnmPresenterWriteOps{}; }

GnmSubmitAttemptOps GnmResourceOwner::attemptOps() { return {this, markAttemptedCallback, firstUseEligibleCallback}; }

bool GnmResourceOwner::publishCallback(void* context, const GnmMemoryView* views, std::size_t count) {
    auto* owner = static_cast<GnmResourceOwner*>(context);
    if (!owner) return false;
    std::unique_lock<std::mutex> lock(owner->mutex_, std::try_to_lock);
    return lock.owns_lock() && owner->ready() && owner->policy_.publish(views, count);
}

bool GnmResourceOwner::markAttemptedCallback(void* context, const GnmPresenterResources& resources, const GnmPreparedPresent& prepared) { return context && static_cast<GnmResourceOwner*>(context)->markSubmissionAttempted(resources, prepared); }

bool GnmResourceOwner::firstUseEligibleCallback(void* context) { return context && static_cast<GnmResourceOwner*>(context)->firstUseEligible(); }

}
