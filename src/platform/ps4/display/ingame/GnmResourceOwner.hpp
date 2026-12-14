#pragma once

#include "platform/ps4/display/ingame/GnmPublishPolicy.hpp"
#include "platform/ps4/display/ingame/GnmSubmitAdapter.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>

namespace Winshipping::Ps4::Ingame {

// Owns the five Direct allocations for one presenter slot. A submit attempt
// reserves them until an exact completion path and a presenter retirement receipt;
// an ambiguous or failed native call keeps them reserved. The overlay EOP
// alone does not establish tail completion. Keep this object alive through
// the game process once markSubmissionAttempted succeeds.
// The caller serializes releaseUnsubmitted with any prepare using resources().
class GnmResourceOwner {
public:
    GnmResourceOwner(GnmMemoryOps memoryOps, GnmPublishOps publishOps);
    GnmResourceOwner(const GnmResourceOwner&) = delete;
    GnmResourceOwner& operator=(const GnmResourceOwner&) = delete;

    GnmMemoryError acquire(GnmPresenterMemorySizes sizes);
    GnmMemoryError releaseUnsubmitted();
    // Irreversible callback pin: resources stay mapped through process exit,
    // including if a later import check or native submission is ambiguous.
    bool pinProcessLifetime();
    bool markSubmissionAttempted(const GnmPresenterResources& resources, const GnmPreparedPresent& prepared);
    // The protocol proof and presenter receipt must both name the exact attempted submission.
    // Only the five owned allocations become reusable; the game scanout surface is never owned here.
    bool completeVerifiedTerminal(const GnmTerminalCompletionProof& proof, const GnmPresenterRetirementReceipt& receipt);
    // Production-only practical retirement after correlated event, body fence, and later-flip policy.
    bool completeAfterFlip(const NativeFlipCompletionCandidate& flip, const GnmPresenterRetirementReceipt& receipt);
    bool ready() const;
    // Only a never-submitted allocation may use the one-shot serial-0 path.
    bool firstUseEligible() const;
    bool submitted() const;
    bool processLifetimePinned() const noexcept;
    std::uint64_t sequence() const noexcept;
    GnmPresenterResources resources() const;
    GnmMemoryView submittedFence(const GnmCompletionIdentity& identity) const;
    GnmPresenterWriteOps writeOps();
    GnmSubmitAttemptOps attemptOps();

private:
    enum class State { Empty, Ready, Incomplete, Submitted };
    static bool publishCallback(void* context, const GnmMemoryView* views, std::size_t count);
    static bool markAttemptedCallback(void* context, const GnmPresenterResources& resources, const GnmPreparedPresent& prepared);
    static bool firstUseEligibleCallback(void* context);
    bool anyActive() const;
    GnmMemoryError releaseUnsubmittedLocked();

    GnmMemoryLease pixels_;
    GnmMemoryLease shader_;
    GnmMemoryLease table_;
    GnmMemoryLease fence_;
    GnmMemoryLease commands_;
    GnmPublishPolicy policy_;
    mutable std::mutex mutex_;
    std::atomic<State> state_{State::Empty};
    GnmPreparedPresent attempted_{};
    std::atomic<bool> lifetimePinned_{};
    std::atomic<bool> everSubmitted_{};
    std::atomic<std::uint64_t> sequence_{2u};
};

}
