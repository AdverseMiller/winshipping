#pragma once

#include "platform/ps4/display/ingame/FramePlanHandoff.hpp"
#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"
#include "platform/ps4/display/ingame/GnmIntegratedOverlay.hpp"
#include "platform/ps4/display/ingame/GnmMemory.hpp"
#include "platform/ps4/display/ingame/NativeFlipEventCompletion.hpp"
#include "platform/ps4/display/ingame/ShaderBundle.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

namespace Winshipping::Ps4::Ingame {

struct GnmPresenterResources {
    const GnmMemoryLease* pixels{};
    const GnmMemoryLease* shader{};
    const GnmMemoryLease* table{};
    const GnmMemoryLease* fence{};
    const GnmMemoryLease* commands{};
};

struct GnmPresenterWriteOps {
    void* context{};
    // Must make all CPU writes in the five verified GPU mappings visible before a submit.
    // It must not submit GPU work itself. Failure means no submission may be attempted.
    bool (*publish)(void*, const GnmMemoryView*, std::size_t){};
};

struct GnmPresenterClock { void* context{}; std::uint64_t (*nowNs)(void*){}; };

struct GnmPresentRequest {
    RegisteredSurface surface{};
    FlipSubmission submission{};
    GnmIntegratedInput game{};
    GnmPresenterResources resources{};
    GnmPresenterWriteOps writes{};
    GnmPresenterClock clock{};
    ShaderBundle shader{};
    std::uint32_t slot{};
    std::uint64_t flipArg{};
    // Optional candidate from a separate Direct Onion terminal-fence lease.
    // The caller retains that lease through submit and verifies its coherence.
    GnmTerminalFenceRequest terminalFence{};
    GnmDescriptorPolicy descriptorPolicy{GnmDescriptorPolicy::Conservative};
    // Only for a dedicated, pinned pixel lease with no writer outside this presenter.
    bool reusePublishedPixels{};
};

struct GnmPreparedPresent {
    GnmIntegratedPacket packet{};
    FramePlanHandoffResult frame{};
    GnmSlotTicket ticket{};
    std::array<std::uint64_t, 5> resourceAddresses{};
    GnmCompletionIdentity completionIdentity{};
    GnmTerminalFenceRequest terminalFence{};
};

enum class GnmFramePresentError { None, Busy, NoFrame, InvalidRequest, InvalidResources, InvalidShader, InvalidFrame, FramePlanRejected, ResourceBusy, SlotUnavailable, PacketRejected, PublishFailed, StaleFrame };
constexpr std::size_t GnmFramePresentErrorCount = static_cast<std::size_t>(GnmFramePresentError::StaleFrame) + 1u;

struct GnmPresenterMetrics {
    std::uint64_t attempts{};
    std::uint64_t prepared{};
    std::array<std::uint64_t, GnmFramePresentErrorCount> skipped{};
    std::uint64_t timedSamples{};
    std::uint64_t lastPrepareNs{};
    std::uint64_t peakPrepareNs{};
    std::uint64_t pixelUploads{};
    std::uint64_t pixelCacheHits{};
};

struct GnmFramePresentResult {
    GnmPreparedPresent prepared{};
    GnmFramePresentError error{GnmFramePresentError::InvalidRequest};
    FramePlanHandoffError frameError{FramePlanHandoffError::None};
    GnmSlotError slotError{GnmSlotError::None};
    GnmIntegratedOverlayError overlayError{GnmIntegratedOverlayError::None};
    PlanError compositorError{PlanError::None};
    explicit operator bool() const { return error == GnmFramePresentError::None; }
};

class GnmPresenterRetirementReceipt {
public:
    GnmPresenterRetirementReceipt(const GnmPresenterRetirementReceipt&) = default;
    GnmPresenterRetirementReceipt(GnmPresenterRetirementReceipt&&) = default;
    GnmPresenterRetirementReceipt& operator=(const GnmPresenterRetirementReceipt&) = delete;
    GnmPresenterRetirementReceipt& operator=(GnmPresenterRetirementReceipt&&) = delete;
    const GnmCompletionIdentity& identity() const noexcept { return identity_; }
    bool matches(const GnmCompletionIdentity& identity) const { return sameGnmCompletionIdentity(identity_, identity); }

private:
    friend class GnmFramePresenter;
    explicit GnmPresenterRetirementReceipt(const GnmCompletionIdentity& identity) : identity_(identity) {}
    const GnmCompletionIdentity identity_;
};

// A game-process handoff from the runtime's raster mailbox to caller-owned GPU mappings.
// The caller must keep all five memory leases and the surface registration alive across
// prepare and the original GNM submit; this class retains addresses, not lease ownership.
// The integrated body's completion label precedes the game's appended prepareFlip tail,
// so label-only retirement is disabled. Keep all five overlay leases until a
// separately verified post-tail completion; the game owns scanout lifetime.
// Mark a submission attempted before calling the native GNM function.
class GnmFramePresenter {
public:
    GnmFramePresenter(const FrameMailbox& mailbox, std::uint32_t slotCount, std::uint32_t generation);
    GnmFramePresenter(const GnmFramePresenter&) = delete;
    GnmFramePresenter& operator=(const GnmFramePresenter&) = delete;

    GnmFramePresentResult prepare(const GnmPresentRequest& request);
    bool usesMailbox(const FrameMailbox& mailbox) const { return &mailbox_ == &mailbox; }
    // Serial 0 is valid only before this presenter has submitted any GPU work.
    bool firstUseEligible() const;
    bool stillCurrent(const GnmPreparedPresent& prepared) const;
    bool markSubmissionAttempted(const GnmPreparedPresent& prepared);
    bool cancelUnsubmitted(const GnmPreparedPresent& prepared);
    // Retains the slot even for a matching overlay EOP label: the appended tail is later GPU work.
    bool retire(const GnmPreparedPresent& prepared, std::uint64_t coherentCompletionLabel);
    // Only a protocol-produced terminal proof for this exact submission may release the five overlay leases.
    std::optional<GnmPresenterRetirementReceipt> retireVerifiedTerminal(const GnmPreparedPresent& prepared, const GnmTerminalCompletionProof& proof);
    // Production-only practical retirement. Caller independently samples the body fence and later VideoOut flip.
    std::optional<GnmPresenterRetirementReceipt> retireAfterFlip(const GnmPreparedPresent& prepared, const NativeFlipCompletionCandidate& flip, std::uint64_t coherentCompletionLabel);
    bool allRetired() const;
    GnmPresenterMetrics metrics() const;

private:
    struct Range { std::uint64_t address{}; std::uint64_t bytes{}; };
    struct Pending { GnmSlotTicket ticket{}; FramePlanHandoffResult frame{}; std::array<Range, 5> resources{}; GnmCompletionIdentity completionIdentity{}; GnmTerminalFenceRequest terminalFence{}; bool attempted{}; };
    struct PublishedPixels { void* cpuAddress{}; std::uint64_t gpuAddress{}; std::size_t requestedBytes{}; std::size_t usableBytes{}; std::uint32_t pixelBytes{}; std::uint64_t generation{}; std::uint64_t revision{}; bool valid{}; };

    bool owns(const GnmPreparedPresent& prepared) const;
    bool resourcesBusy(const std::array<Range, 5>& resources) const;

    const FrameMailbox& mailbox_;
    GnmSlotRetirement slots_;
    mutable std::mutex mutex_;
    std::array<Pending, 8> pending_{};
    PublishedPixels publishedPixels_{};
    bool everAttempted_{};
    GnmPresenterMetrics metrics_{};
    std::atomic<std::uint64_t> lockBusySkipped_{};
};

}
