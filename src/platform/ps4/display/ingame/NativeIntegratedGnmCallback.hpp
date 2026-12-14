#pragma once

#include "platform/ps4/display/ingame/GnmResourceOwner.hpp"
#include "platform/ps4/display/ingame/NativeGnmTerminalFence.hpp"
#include "platform/ps4/display/ingame/NativeGnmTerminalObservation.hpp"
#include "platform/ps4/display/ingame/NativePassiveImportInspection.hpp"
#include "platform/ps4/display/ingame/NativeVideoOutInstallationGate.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace Winshipping::Ps4::Ingame {

enum class NativeIntegratedGnmMode : std::uint8_t { VerifiedTerminal, ExistingGameTerminalOnce, ExistingGameTerminalBurst, ProductionRing };

enum class NativeProductionFaultReason : std::uint32_t { None, RegistrationChanged, VideoOutGateLost, FlipArmFailed, FlipEventError, FlipStatusReadFailed, FlipStatusInvalid, FlipCandidateMismatch, FlipPollUnknown, CandidateWithoutPending, CandidateUnavailable, CandidateClockRegressed, PairUnavailable, FenceInvalid, RetirementFailed, SubmitUnaccepted, SubmitWithoutTicket, Count };

struct NativeProductionFaultTrace {
    std::atomic<std::uint32_t> lastReason{};
    std::atomic<std::uint32_t> preSubmitRebinds{};
    std::atomic<std::uint64_t> counts[static_cast<std::uint32_t>(NativeProductionFaultReason::Count)]{};
};

struct NativeProductionBusyTrace {
    std::atomic<std::uint64_t> dispatchLock{};
    std::atomic<std::uint64_t> heldLock{};
    std::atomic<std::uint64_t> surfaceMismatch{};
    std::atomic<std::uint64_t> noReadySlot{};
};

enum class NativeProductionPassReason : std::uint32_t { MissingOriginal, NotArmed, DispatchingState, VideoOutGateUnavailable, FrameUnavailable, SurfaceUnavailable, UnsupportedSurface, Faulted, InitialSurfaceBind, DispatchLockBusy, HeldLockBusy, SurfaceMismatch, NoReadySlot, OwnerUnavailable, StateBusy, AdapterPassThrough, AdapterRetainedTicket, ModifiedSubmitRejected, Count };

struct NativeProductionPassTrace {
    std::uint32_t magic{0x50534e57u};
    std::uint32_t version{1u};
    std::atomic<std::uint64_t> callbacks{};
    std::atomic<std::uint64_t> highestSeenFlipArg{};
    std::atomic<std::uint64_t> reasons[static_cast<std::size_t>(NativeProductionPassReason::Count)]{};
    std::atomic<std::uint64_t> adapterStages[static_cast<std::size_t>(GnmSubmitAdapterStage::Rewritten) + 1u]{};
    std::atomic<std::uint64_t> presenterErrors[GnmFramePresentErrorCount]{};
};

static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(offsetof(NativeProductionPassTrace, callbacks) == 8u && offsetof(NativeProductionPassTrace, highestSeenFlipArg) == 16u && offsetof(NativeProductionPassTrace, reasons) == 24u);

struct NativeIntegratedGnmFrameSet {
    std::shared_ptr<GnmFramePresenter> presenter{};
    std::shared_ptr<GnmResourceOwner> owner{};
};

struct NativeGnmBurstClock {
    void* context{};
    std::uint64_t (*nowNs)(void*){};
};

struct NativeIntegratedGnmSetup {
    std::shared_ptr<FrameMailbox> mailbox{};
    std::shared_ptr<VideoOutRegistrationTracker> registrations{};
    std::shared_ptr<GnmFramePresenter> presenter{};
    std::shared_ptr<GnmResourceOwner> owner{};
    std::shared_ptr<NativeGnmTerminalFence> terminalFence{};
    NativeGnmTerminalReadOps terminalReads{};
    // Optional extra protected reads for a structural tail diagnostic. An
    // empty pair leaves the hot submit path without this diagnostic cost.
    NativeGnmTerminalTailReadOps terminalTailReads{};
    NativeVideoOutInstallationGate videoOutGate{};
    ShaderBundle shader{};
    std::uint32_t slot{};
    // One-shot first use requires zero here and completedGpuSerialVerified=false.
    // Continuous mode requires externally verified GPU completion state.
    std::uint64_t completedGpuSerial{};
    bool completedGpuSerialVerified{};
    NativeIntegratedGnmMode mode{NativeIntegratedGnmMode::VerifiedTerminal};
    GnmDescriptorPolicy descriptorPolicy{GnmDescriptorPolicy::Conservative};
    // The first frame uses presenter/owner above; each additional frame uses
    // one distinct process-lifetime pinned pair. Burst mode is opt-in only.
    std::vector<NativeIntegratedGnmFrameSet> burstFrames{};
    std::uint32_t burstDelaySeconds{};
    NativeGnmBurstClock burstClock{};
    std::shared_ptr<NativeFlipEventCompletion> productionFlip{};
    std::vector<std::shared_ptr<NativeFlipEventCompletion>> productionExtraFlips{};
    NativeFlipEventOps productionFlipOps{};
};

struct NativeProductionGnmStatus {
    bool armed{};
    bool initialSubmissionReady{};
    bool coherentCompletionAvailable{};
    bool faulted{};
    NativeProductionFaultReason lastFaultReason{NativeProductionFaultReason::None};
    std::uint32_t readySlots{};
    std::uint32_t pendingSlots{};
    std::uint64_t submitted{};
    std::uint64_t accepted{};
    std::uint64_t retired{};
    std::uint64_t skippedNoSurface{};
    std::uint64_t skippedBusy{};
    std::uint64_t skippedDispatchLock{};
    std::uint64_t skippedHeldLock{};
    std::uint64_t skippedSurfaceMismatch{};
    std::uint64_t skippedNoReadySlot{};
    std::uint64_t completionAmbiguous{};
    std::uint64_t lastCompletionSerial{};
    std::uint64_t lastFlipArg{};
    std::uint32_t lastSlot{};
    std::uint64_t sequence{};
};

// Arms one process-lifetime callback after inspecting the exact native import.
// The callback retains the tracker, presenter, owner, and same mailbox used by
// the presenter for the entire process lifetime. The shader and all five
// Direct allocations must be ready before arming; a frame may arrive later.
// Until a valid mailbox frame is available, every call passes through unchanged.
// This does not install a hook.
// VerifiedTerminal holds one attempted ticket until a terminal proof and
// presenter receipt allow rearming. ProductionRing uses separate pinned pairs
// and one flip observer per pair so multiple frames can remain in flight.
// Each pair requires an exact event, the body EOP value, and a later flip
// before reuse. This is a practical
// completion policy; real-console tail ordering still needs live validation.
// ExistingGameTerminalOnce copies a validated game 0x81 tail unchanged, holds
// every attempted resource and ticket for process lifetime, and cannot rearm.
// It is an opt-in first-pixel diagnostic, not a continuous renderer.
// ExistingGameTerminalBurst uses a bounded pool of distinct pinned pairs and
// permanently passes through after its frame budget or wall-clock deadline.
// ProductionRing is a separate opt-in path with full-viewport pinned leases.
bool prepareNativeIntegratedGnmCallback(const NativeIntegratedGnmSetup& setup, PassiveImportSnapshot& output);
std::optional<GnmPreparedPresent> snapshotNativeIntegratedGnmHeldPresent();
// Reports only a CPU-observed candidate. It cannot authorize retirement.
std::optional<NativeGnmTerminalObservationReport> pollNativeIntegratedGnmTerminalObservation();
bool rearmNativeIntegratedGnmCallback(const GnmTerminalCompletionProof& proof, const GnmPresenterRetirementReceipt& receipt);
bool pollNativeProductionGnmCompletion();
NativeProductionGnmStatus snapshotNativeProductionGnmStatus();

}

extern "C" std::int32_t winshipping_ps4_integrated_gnm_submit(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg);
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeProductionFaultTrace winshipping_ps4_production_fault_trace;
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeProductionBusyTrace winshipping_ps4_production_busy_trace;
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeProductionPassTrace winshipping_ps4_production_pass_trace;
