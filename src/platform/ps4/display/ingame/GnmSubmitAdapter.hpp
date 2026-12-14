#pragma once

#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"
#include "platform/ps4/display/ingame/GnmFlipTail.hpp"
#include "platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct GnmSubmitCall {
    std::uint32_t count{};
    void** direct{};
    std::uint32_t* directBytes{};
    void** compute{};
    std::uint32_t* computeBytes{};
    std::uint32_t handle{};
    std::uint32_t index{};
    std::uint32_t flipMode{};
    std::int64_t flipArg{};
};

struct GnmSubmitReadOps {
    void* context{};
    bool (*read)(void*, const void*, void*, std::size_t){};
    // Must verify every page of the entire range is mapped and readable; a first/last-byte probe is insufficient.
    bool (*readable)(void*, const void*, std::size_t){};
};
// The caller must verify this is the underlying GNM function with the correct ABI, not the hook entry.
// The reentry guard cannot break recursion if this callback routes back to the adapter.
struct GnmSubmitOriginal { void* context{}; std::int32_t (*call)(void*, const GnmSubmitCall&){}; };
struct GnmSubmitAttemptOps { void* context{}; bool (*markAttempted)(void*, const GnmPresenterResources&, const GnmPreparedPresent&){}; bool (*firstUseEligible)(void*){}; };
// Optional terminal-fence session. arm may fill only preSubmitFenceValue; all
// other fields bind the prepared packet. A false result must leave the session
// unarmed. Once markSubmissionAttempted is called, the caller retains the
// session and all five presenter leases even if a later step fails.
struct GnmSubmitTerminalOps {
    void* context{};
    bool (*arm)(void*, GnmCompletionBinding&){};
    bool (*cancelBeforeAttempt)(void*){};
    bool (*markSubmissionAttempted)(void*){};
    bool (*markOriginalReturned)(void*, bool){};
};
// Optional diagnostics for the copied terminal tail. A failed begin cancels
// only before any submit attempt. The after callback cannot retire resources.
struct GnmSubmitObservationOps {
    void* context{};
    bool (*begin)(void*, const GnmCompletionBinding&, GnmMemoryView){};
    void (*afterOriginal)(void*, bool){};
};
struct GnmSubmitReentryGuard { std::atomic_flag entered = ATOMIC_FLAG_INIT; };

enum class GnmSubmitAdapterStage : std::uint8_t { NotInvoked, MissingOriginal, ReentryGuard, TerminalConfiguration, InvalidCall, FirstUseRejected, SubmissionBusy, SurfaceUnavailable, DirectArrayRead, ComputeArrayRead, InvalidDirectBuffer, DirectBufferUnreadable, ComputeBufferUnreadable, SuffixRead, ExistingTailUnstable, ExistingTailRejected, PresenterRejected, SurfaceChanged, TerminalArmRejected, TerminalBindingRejected, TerminalObservationRejected, TerminalRecheckRejected, TerminalAttemptRejected, PresenterAttemptRejected, OwnerAttemptRejected, TrackerAttemptRejected, Rewritten };

struct GnmSubmitAdapterDiagnostic {
    GnmSubmitAdapterStage stage{GnmSubmitAdapterStage::NotInvoked};
    // Compact enum ordinals occupy the former padding bytes, preserving the live trace layout.
    std::uint8_t compositorError{};
    std::uint8_t slotError{};
    GnmExistingTerminalError tailError{GnmExistingTerminalError::None};
    GnmFramePresentError presenterError{GnmFramePresentError::None};
    FramePlanHandoffError frameError{FramePlanHandoffError::None};
    GnmIntegratedOverlayError overlayError{GnmIntegratedOverlayError::None};
};

static_assert(static_cast<unsigned>(PlanError::PlaneStillInUse) <= 255u);
static_assert(static_cast<unsigned>(GnmSlotError::SequenceExhausted) <= 255u);
static_assert(offsetof(GnmSubmitAdapterDiagnostic, compositorError) == 1u);
static_assert(offsetof(GnmSubmitAdapterDiagnostic, slotError) == 2u);
static_assert(sizeof(GnmSubmitAdapterDiagnostic) == 20u);

struct GnmSubmitAdapterRequest {
    GnmSubmitCall call{};
    GnmSubmitOriginal original{};
    // Required for rewriting; invoked after packet preparation and immediately before the modified native call.
    // The callback must verify ownership of resources. A false result retains the prepared ticket and calls the original with unchanged arguments.
    GnmSubmitAttemptOps attempt{};
    GnmSubmitReentryGuard* reentry{};
    GnmSubmitReadOps reads{};
    VideoOutRegistrationTracker* registrations{};
    GnmFramePresenter* presenter{};
    GnmPresenterResources resources{};
    GnmPresenterWriteOps writes{};
    GnmPresenterClock clock{};
    ShaderBundle shader{};
    std::uint32_t slot{};
    GnmTerminalFenceRequest terminalFence{};
    // A diagnostic single-use submission may preserve an existing game 0x81 tail.
    // This validates the source tail only; it supplies no GPU completion proof.
    bool requireExistingTerminalTail{};
    // Production ring only: a previously submitted pair may be used after its exact flip event and body fence retired it.
    bool allowRetiredExistingTail{};
    // Production's dedicated presenter slot retains an immutable pixel lease between submissions.
    bool reusePublishedPixels{};
    GnmSubmitTerminalOps terminalOps{};
    GnmSubmitObservationOps observationOps{};
    std::uint64_t completedGpuSerial{};
    bool completedGpuSerialVerified{};
    GnmSubmitAdapterDiagnostic* diagnostic{};
    GnmDescriptorPolicy descriptorPolicy{GnmDescriptorPolicy::Conservative};
};

enum class GnmSubmitAdapterPath { MissingOriginal, PassThrough, Rewritten, PassThroughWithRetainedTicket };

struct GnmSubmitAdapterResult {
    std::int32_t originalResult{};
    GnmSubmitAdapterPath path{GnmSubmitAdapterPath::MissingOriginal};
    // When true, retain all five leases. Rewritten calls require coherent retirement,
    // including ambiguous native failures; PassThroughWithRetainedTicket requires a cancellation retry.
    GnmPreparedPresent prepared{};
    bool holdsTicket{};
};

// This adapter calls a supplied original function exactly once. When rewriting, it holds the
// tracker's lifecycle lease through the original call, excluding cross-thread VideoOut mutation.
// Same-thread nested VideoOut calls can still mutate under the recursive lease. This adapter
// neither installs a hook nor proves CPU/GPU coherence or completion.
GnmSubmitAdapterResult submitIntegratedGnm(const GnmSubmitAdapterRequest& request);

}
