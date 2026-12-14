#include "platform/ps4/display/ingame/NativeIntegratedGnmCallback.hpp"

#include "platform/ps4/display/ingame/NativeFirstDisplayEvents.hpp"
#include "platform/ps4/display/ingame/NativeFirstSurfaceTrace.hpp"
#include "platform/ps4/display/ingame/NativeGnmBurstTrace.hpp"
#include "platform/ps4/display/ingame/NativeGnmSubmitReads.hpp"
#include "platform/ps4/display/ingame/NativeGnmSubmitTrace.hpp"
#include "platform/ps4/display/ingame/GnmCompletionSampler.hpp"

#include <atomic>
#include <array>
#include <chrono>
#include <cstring>
#include <limits>
#include <mutex>
#include <type_traits>
#include <vector>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeGnmSubmitTrace winshipping_ps4_gnm_submit_trace{};
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeGnmBurstTrace winshipping_ps4_gnm_burst_trace{};
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeProductionFaultTrace winshipping_ps4_production_fault_trace{};
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeProductionBusyTrace winshipping_ps4_production_busy_trace{};
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeProductionPassTrace winshipping_ps4_production_pass_trace{};
#ifdef WINSHIPPING_PS4_EARLY_PIXEL
extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeFirstSurfaceTrace winshipping_ps4_first_surface_trace{};
#endif

namespace Winshipping::Ps4::Ingame {
namespace {

using NativeSubmit = decltype(&sceGnmSubmitAndFlipCommandBuffers);
static_assert(sizeof(NativeSubmit) == sizeof(std::uint64_t));
static_assert(std::is_same_v<NativeSubmit, decltype(&winshipping_ps4_integrated_gnm_submit)>);
static_assert(std::atomic<NativeSubmit>::is_always_lock_free);

enum class State : std::uint8_t { Idle, Preparing, Armed, Dispatching, Used };
static_assert(std::atomic<State>::is_always_lock_free);

std::atomic<State> state{State::Idle};
std::atomic<NativeSubmit> original{nullptr};
std::atomic<bool> productionConfigured{};
std::atomic<std::uint64_t> nextTerminalToken{1u};
std::atomic<std::uint32_t> nextBurstFrame{};
std::atomic<std::uint64_t> firstBurstEligibleNs{};
std::atomic<bool> burstExpired{};
NativeIntegratedGnmSetup configuration{};
std::vector<std::uint32_t> shaderWords;
GnmSubmitReentryGuard reentry;
std::mutex heldMutex;
std::mutex productionDispatchMutex;
std::atomic_flag productionPollActive = ATOMIC_FLAG_INIT;
GnmPreparedPresent heldPrepared{};
RegisteredSurface productionSurface{};
struct ProductionPendingFrame { GnmPreparedPresent prepared{}; std::optional<NativeFlipCompletionCandidate> candidate{}; bool active{}; };
std::array<ProductionPendingFrame, 6u> productionPending{};
std::array<bool, 6u> productionReadyPolling{};
std::uint32_t productionReadyPollCursor{};
std::atomic<bool> productionFaulted{};
std::atomic<std::uint64_t> productionSequence{2u};
std::atomic<std::uint64_t> productionSubmitted{};
std::atomic<std::uint64_t> productionAccepted{};
std::atomic<std::uint64_t> productionRetired{};
std::atomic<std::uint64_t> productionSkippedNoSurface{};
std::atomic<std::uint64_t> productionSkippedBusy{};
std::atomic<std::uint64_t> productionAmbiguous{};
std::atomic<std::uint64_t> productionLastSerial{};
std::atomic<std::uint64_t> productionLastFlipArg{};
std::atomic<std::uint32_t> productionLastSlot{};
constexpr std::uint32_t MaximumPreSubmitRebinds = 16u;
std::uint32_t productionConsecutiveRebinds{};
bool heldRewritten{};
bool heldPathRewritten{};
bool observationBegun{};
NativeGnmTerminalObservation heldObservation;

struct AttemptContext { NativeIntegratedGnmSetup* setup; GnmResourceOwner* owner; NativeFlipEventCompletion* flip{}; bool production{}; bool flipBegun{}; };

bool validTerminalSetup(const NativeIntegratedGnmSetup& setup) {
    if (setup.mode == NativeIntegratedGnmMode::ExistingGameTerminalOnce || setup.mode == NativeIntegratedGnmMode::ExistingGameTerminalBurst || setup.mode == NativeIntegratedGnmMode::ProductionRing) return !setup.terminalFence && !setup.terminalReads.cpuReadable && !setup.terminalReads.readAcquire32 && !setup.terminalTailReads.readable && !setup.terminalTailReads.read;
    if (setup.mode != NativeIntegratedGnmMode::VerifiedTerminal || !setup.terminalFence || !setup.terminalReads.cpuReadable || !setup.terminalReads.readAcquire32 || (setup.terminalTailReads.readable != nullptr) != (setup.terminalTailReads.read != nullptr)) return false;
    const GnmMemoryView view = setup.terminalFence->view();
    return view.cpuAddress && view.gpuAddress && view.requestedBytes >= sizeof(std::uint32_t);
}

std::int64_t signedFlipArg(std::uint64_t value) { std::int64_t result{}; std::memcpy(&result, &value, sizeof(result)); return result; }
std::uint64_t unsignedFlipArg(std::int64_t value) { std::uint64_t result{}; std::memcpy(&result, &value, sizeof(result)); return result; }

bool exactBurstSurface(const RegisteredSurface& surface) { return surface.gpuMode == GpuMode::Neo && surface.tilingMode == 0u && surface.pixelFormat == SdrTenBitVideoOutFormat && surface.width == 1920u && surface.height == 1080u && surface.pixelPitch == 1920u && surface.allocationBytes >= 8355840u; }

std::uint64_t steadyNanoseconds() { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
std::uint64_t burstNanoseconds() { return configuration.burstClock.nowNs ? configuration.burstClock.nowNs(configuration.burstClock.context) : steadyNanoseconds(); }

void recordProductionPass(NativeProductionPassReason reason) { winshipping_ps4_production_pass_trace.reasons[static_cast<std::size_t>(reason)].fetch_add(1u, std::memory_order_relaxed); }

void noteProductionCallback(std::uint64_t flipArg) {
    winshipping_ps4_production_pass_trace.callbacks.fetch_add(1u, std::memory_order_relaxed);
    std::uint64_t prior = winshipping_ps4_production_pass_trace.highestSeenFlipArg.load(std::memory_order_relaxed);
    while (prior < flipArg && !winshipping_ps4_production_pass_trace.highestSeenFlipArg.compare_exchange_weak(prior, flipArg, std::memory_order_relaxed, std::memory_order_relaxed)) {}
}

void recordProductionAdapter(const GnmSubmitAdapterDiagnostic& diagnostic) {
    const std::size_t stage = static_cast<std::size_t>(diagnostic.stage);
    if (stage < std::size(winshipping_ps4_production_pass_trace.adapterStages)) winshipping_ps4_production_pass_trace.adapterStages[stage].fetch_add(1u, std::memory_order_relaxed);
    const std::size_t presenterError = static_cast<std::size_t>(diagnostic.presenterError);
    if (diagnostic.presenterError != GnmFramePresentError::None && presenterError < GnmFramePresentErrorCount) winshipping_ps4_production_pass_trace.presenterErrors[presenterError].fetch_add(1u, std::memory_order_relaxed);
}

void expireBurst() {
    burstExpired.store(true, std::memory_order_release);
    winshipping_ps4_gnm_burst_trace.expired.store(1u, std::memory_order_release);
    winshipping_ps4_gnm_burst_trace.stage.store(5u, std::memory_order_release);
    State armed = State::Armed;
    state.compare_exchange_strong(armed, State::Used, std::memory_order_acq_rel, std::memory_order_acquire);
}

bool burstDeadlinePassed() {
    if (configuration.mode != NativeIntegratedGnmMode::ExistingGameTerminalBurst) return false;
    if (burstExpired.load(std::memory_order_acquire)) return true;
    const std::uint64_t first = firstBurstEligibleNs.load(std::memory_order_acquire);
    const std::uint64_t now = burstNanoseconds();
    if (!first || now < first || now - first < static_cast<std::uint64_t>(configuration.burstDelaySeconds) * 1000000000ull + 3000000000ull) return false;
    expireBurst();
    return true;
}

std::int32_t callOriginal(void* context, const GnmSubmitCall& call) {
    const auto target = *static_cast<NativeSubmit*>(context);
    return target(call.count, call.direct, call.directBytes, call.compute, call.computeBytes, call.handle, call.index, call.flipMode, unsignedFlipArg(call.flipArg));
}

bool markAttemptedWithVideoOutGate(void* raw, const GnmPresenterResources& resources, const GnmPreparedPresent& prepared) {
    auto& attempt = *static_cast<AttemptContext*>(raw);
    if (burstDeadlinePassed() || !attempt.setup->videoOutGate.allSlotsInstalled || !attempt.setup->videoOutGate.allSlotsInstalled(attempt.setup->videoOutGate.context.get())) return false;
    if (attempt.production) {
        if (!attempt.flip || !attempt.flip->beginSubmit(prepared.completionIdentity, steadyNanoseconds())) return false;
        attempt.flipBegun = true;
    }
    return attempt.owner->markSubmissionAttempted(resources, prepared);
}

bool firstUseEligibleWithVideoOutGate(void* raw) {
    auto& attempt = *static_cast<AttemptContext*>(raw);
    return !burstDeadlinePassed() && attempt.setup->videoOutGate.allSlotsInstalled && attempt.setup->videoOutGate.allSlotsInstalled(attempt.setup->videoOutGate.context.get()) && (attempt.production ? attempt.owner->ready() : attempt.owner->firstUseEligible());
}

NativeIntegratedGnmFrameSet productionFrame(std::uint32_t index) {
    if (!index) return {configuration.presenter, configuration.owner};
    return index <= configuration.burstFrames.size() ? configuration.burstFrames[index - 1u] : NativeIntegratedGnmFrameSet{};
}

std::shared_ptr<NativeFlipEventCompletion> productionFlip(std::uint32_t index) {
    if (!index) return configuration.productionFlip;
    return index <= configuration.productionExtraFlips.size() ? configuration.productionExtraFlips[index - 1u] : nullptr;
}

std::uint32_t productionPendingCount() {
    std::uint32_t count{};
    for (const auto& pending : productionPending) {
        if (pending.active) ++count;
    }
    return count;
}

void recordProductionFault(NativeProductionFaultReason reason) {
    const auto index = static_cast<std::uint32_t>(reason);
    if (!index || index >= static_cast<std::uint32_t>(NativeProductionFaultReason::Count)) return;
    winshipping_ps4_production_fault_trace.counts[index].fetch_add(1u, std::memory_order_relaxed);
    winshipping_ps4_production_fault_trace.lastReason.store(index, std::memory_order_release);
}

NativeProductionFaultReason flipPollFaultReason(NativeFlipPollFault reason) {
    switch (reason) {
        case NativeFlipPollFault::EventError: return NativeProductionFaultReason::FlipEventError;
        case NativeFlipPollFault::EventSerialExhausted: return NativeProductionFaultReason::FlipPollUnknown;
        case NativeFlipPollFault::StatusReadFailed: return NativeProductionFaultReason::FlipStatusReadFailed;
        case NativeFlipPollFault::StatusInvalid: return NativeProductionFaultReason::FlipStatusInvalid;
        case NativeFlipPollFault::CandidateMismatch: return NativeProductionFaultReason::FlipCandidateMismatch;
        default: return NativeProductionFaultReason::FlipPollUnknown;
    }
}

void faultProduction(NativeProductionFaultReason reason) {
    recordProductionFault(reason);
    productionFaulted.store(true, std::memory_order_release);
    productionAmbiguous.fetch_add(1u, std::memory_order_relaxed);
    productionSequence.fetch_add(2u, std::memory_order_release);
    if (configuration.productionFlip) configuration.productionFlip->invalidate();
    for (const auto& flip : configuration.productionExtraFlips) {
        if (flip) flip->invalidate();
    }
}

bool rebindWhenIdle(NativeProductionFaultReason reason) {
    if (productionPendingCount() || productionConsecutiveRebinds >= MaximumPreSubmitRebinds || !configuration.productionFlip) return false;
    for (std::uint32_t index = 0u; index <= configuration.productionExtraFlips.size(); ++index) {
        const auto flip = productionFlip(index);
        if (!flip || !flip->resetUnsubmitted()) return false;
    }
    recordProductionFault(reason);
    winshipping_ps4_production_fault_trace.preSubmitRebinds.fetch_add(1u, std::memory_order_relaxed);
    ++productionConsecutiveRebinds;
    productionSurface = {};
    productionSequence.fetch_add(2u, std::memory_order_release);
    return true;
}

bool productionFenceReadable(void* context, const void* address, std::size_t bytes) {
    auto* reads = static_cast<GnmSubmitReadOps*>(context);
    return reads->readable && reads->readable(reads->context, address, bytes);
}

bool productionFenceAcquire64(void* context, const std::uint64_t* address, std::uint64_t& value) {
    if (!productionFenceReadable(context, address, sizeof(value))) return false;
    value = __atomic_load_n(address, __ATOMIC_ACQUIRE);
    return true;
}

bool distinctFrameRanges(const NativeIntegratedGnmSetup& setup) {
    struct Range { std::uint64_t address; std::uint64_t bytes; };
    std::array<Range, 180u * GnmPresenterMemoryCount> ranges{};
    std::size_t count{};
    const auto inspect = [&](const std::shared_ptr<GnmResourceOwner>& owner) {
        const auto resources = owner->resources();
        const std::array<const GnmMemoryLease*, GnmPresenterMemoryCount> leases{{resources.pixels, resources.shader, resources.table, resources.fence, resources.commands}};
        for (const auto* lease : leases) {
            if (!lease || count == ranges.size()) return false;
            const auto view = lease->view();
            if (!view.gpuAddress || !view.usableBytes || view.gpuAddress >= (1ull << 48) || view.usableBytes > (1ull << 48) - view.gpuAddress) return false;
            for (std::size_t index = 0; index < count; ++index) {
                const auto& range = ranges[index];
                if (view.gpuAddress < range.address + range.bytes && range.address < view.gpuAddress + view.usableBytes) return false;
            }
            ranges[count++] = {view.gpuAddress, view.usableBytes};
        }
        return true;
    };
    if (!inspect(setup.owner)) return false;
    for (const auto& frame : setup.burstFrames) {
        if (!inspect(frame.owner)) return false;
    }
    return true;
}

bool armTerminal(void* raw, GnmCompletionBinding& binding) {
    auto& setup = *static_cast<NativeIntegratedGnmSetup*>(raw);
    return setup.terminalFence && setup.terminalFence->arm(binding, setup.terminalReads);
}

bool cancelTerminalBeforeAttempt(void* raw) {
    auto& setup = *static_cast<NativeIntegratedGnmSetup*>(raw);
    return setup.terminalFence && setup.terminalFence->cancelBeforeAttempt();
}

bool markTerminalAttempted(void* raw) {
    auto& setup = *static_cast<NativeIntegratedGnmSetup*>(raw);
    return setup.terminalFence && setup.terminalFence->markSubmissionAttempted(setup.terminalReads);
}

bool markTerminalReturned(void* raw, bool accepted) {
    auto& setup = *static_cast<NativeIntegratedGnmSetup*>(raw);
    return setup.terminalFence && setup.terminalFence->markOriginalReturned(accepted);
}

bool beginTerminalObservation(void* raw, const GnmCompletionBinding& binding, GnmMemoryView commands) {
    auto& setup = *static_cast<NativeIntegratedGnmSetup*>(raw);
    heldObservation = {};
    observationBegun = heldObservation.begin(binding, commands, setup.terminalTailReads, setup.terminalFence, setup.terminalReads) == NativeGnmTerminalObservationError::None;
    if (!observationBegun) heldObservation = {};
    return observationBegun;
}

void afterTerminalOriginal(void*, bool accepted) { if (observationBegun) heldObservation.pollAfterOriginal(accepted); }

std::int32_t forward(NativeSubmit target, const GnmSubmitCall& call) { return target ? callOriginal(&target, call) : -1; }

std::int32_t dispatch(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg) {
    NativeSubmit target = original.load(std::memory_order_acquire);
    const GnmSubmitCall call{count, direct, directBytes, compute, computeBytes, handle, index, flipMode, signedFlipArg(flipArg)};
    const State entryState = state.load(std::memory_order_acquire);
    const bool production = productionConfigured.load(std::memory_order_acquire);
    if (production) noteProductionCallback(flipArg);
    std::uint32_t traceSequence{};
    NativeGnmSubmitTraceSlot* const traceSlot = winshipping_ps4_gnm_submit_trace.begin(traceSequence);
    NativeGnmSubmitTraceRecord trace{};
    GnmSubmitReadOps traceReads{};
    if (traceSlot) {
        trace.sequence = traceSequence;
        trace.count = count;
        trace.handle = handle;
        trace.index = index;
        trace.flipMode = flipMode;
        trace.entryState = static_cast<std::uint8_t>(entryState);
        traceReads = makeNativeGnmSubmitReadOps();
        captureNativeGnmSubmitTraceTail(call, traceReads, trace.before, traceSequence == 1u);
    }
    const auto finish = [&](std::int32_t result, GnmSubmitAdapterPath path, bool holdsTicket) {
        if (traceSlot) {
            trace.originalResult = result;
            trace.path = path;
            trace.exitState = static_cast<std::uint8_t>(state.load(std::memory_order_acquire));
            trace.holdsTicket = holdsTicket;
            captureNativeGnmSubmitTraceTail(call, traceReads, trace.after, traceSequence == 1u);
            traceSlot->publish(trace);
        }
        return result;
    };
    if (!target) { if (production) recordProductionPass(NativeProductionPassReason::MissingOriginal); trace.dispatchStage = NativeGnmDispatchStage::MissingOriginal; return finish(-1, GnmSubmitAdapterPath::MissingOriginal, false); }
    const std::uint64_t traceOrder = firstGnmSubmitEvent.begin();
    if (traceOrder) {
        RegisteredSurface trackedSurface{};
        const bool tracked = entryState == State::Armed && configuration.registrations && configuration.registrations->trySnapshot(handle, index, trackedSurface);
        firstGnmSubmitEvent.publish({NativeFirstDisplayEventKind::GnmSubmit, traceOrder, static_cast<std::int32_t>(handle), static_cast<std::int32_t>(index), static_cast<std::int32_t>(count), NativeFirstDisplayResultUnknown, tracked, entryState == State::Armed});
    }
    if (entryState != State::Armed) { if (production) recordProductionPass(entryState == State::Dispatching ? NativeProductionPassReason::DispatchingState : NativeProductionPassReason::NotArmed); trace.dispatchStage = NativeGnmDispatchStage::GateUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
    if (!configuration.videoOutGate.allSlotsInstalled || !(configuration.videoOutGate.ready ? configuration.videoOutGate.ready(configuration.videoOutGate.context.get()) : configuration.videoOutGate.allSlotsInstalled(configuration.videoOutGate.context.get()))) { if (production) recordProductionPass(NativeProductionPassReason::VideoOutGateUnavailable); trace.dispatchStage = NativeGnmDispatchStage::GateUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
    FrameSnapshot frame{};
#if defined(WINSHIPPING_PS4_EARLY_PIXEL)
    constexpr bool requireEarlyPixelSnapshot = true;
#else
    constexpr bool requireEarlyPixelSnapshot = false;
#endif
    // The production presenter takes its own immutable snapshot. A second try-lock here can drop a complete game frame while the producer publishes.
    if ((!production || requireEarlyPixelSnapshot) && (!configuration.mailbox->trySnapshot(frame) || !frame.active || !frame.frame)) { if (production) recordProductionPass(NativeProductionPassReason::FrameUnavailable); trace.dispatchStage = NativeGnmDispatchStage::FrameUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
    RegisteredSurface surface{};
    if (!configuration.registrations->trySnapshot(handle, index, surface)) { if (production) { productionSkippedNoSurface.fetch_add(1u, std::memory_order_relaxed); recordProductionPass(NativeProductionPassReason::SurfaceUnavailable); } trace.dispatchStage = NativeGnmDispatchStage::SurfaceUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
#ifdef WINSHIPPING_PS4_EARLY_PIXEL
    if (winshipping_ps4_first_surface_trace.phase.load(std::memory_order_acquire) == 0u) winshipping_ps4_first_surface_trace.capture(surface, frame.frame->data(), frame.frame->size());
#endif
    const bool burst = configuration.mode == NativeIntegratedGnmMode::ExistingGameTerminalBurst;
    std::uint32_t burstIndex{};
    std::unique_lock<std::mutex> productionDispatchLock;
    std::shared_ptr<GnmResourceOwner> selectedOwner = configuration.owner;
    std::shared_ptr<GnmFramePresenter> selectedPresenter = configuration.presenter;
    std::shared_ptr<NativeFlipEventCompletion> selectedFlip;
    if (production) {
        const bool faulted = productionFaulted.load(std::memory_order_acquire);
        if (!exactBurstSurface(surface) || faulted) { productionSkippedNoSurface.fetch_add(1u, std::memory_order_relaxed); recordProductionPass(faulted ? NativeProductionPassReason::Faulted : NativeProductionPassReason::UnsupportedSurface); trace.dispatchStage = NativeGnmDispatchStage::SurfaceUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
        productionDispatchLock = std::unique_lock<std::mutex>(productionDispatchMutex, std::try_to_lock);
        if (!productionDispatchLock.owns_lock()) { productionSkippedBusy.fetch_add(1u, std::memory_order_relaxed); winshipping_ps4_production_busy_trace.dispatchLock.fetch_add(1u, std::memory_order_relaxed); recordProductionPass(NativeProductionPassReason::DispatchLockBusy); trace.dispatchStage = NativeGnmDispatchStage::DispatchBusy; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
        std::unique_lock<std::mutex> lock(heldMutex, std::try_to_lock);
        if (!lock.owns_lock()) { productionSkippedBusy.fetch_add(1u, std::memory_order_relaxed); winshipping_ps4_production_busy_trace.heldLock.fetch_add(1u, std::memory_order_relaxed); recordProductionPass(NativeProductionPassReason::HeldLockBusy); trace.dispatchStage = NativeGnmDispatchStage::DispatchBusy; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
        if (!productionSurface.generation) {
            productionSurface = surface;
            productionSequence.fetch_add(2u, std::memory_order_release);
            recordProductionPass(NativeProductionPassReason::InitialSurfaceBind);
            trace.dispatchStage = NativeGnmDispatchStage::GateUnavailable;
            return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false);
        }
        if (productionSurface.handle != surface.handle || productionSurface.generation != surface.generation) { productionSkippedBusy.fetch_add(1u, std::memory_order_relaxed); winshipping_ps4_production_busy_trace.surfaceMismatch.fetch_add(1u, std::memory_order_relaxed); recordProductionPass(NativeProductionPassReason::SurfaceMismatch); trace.dispatchStage = NativeGnmDispatchStage::GateUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
        const std::uint32_t frameCount = static_cast<std::uint32_t>(configuration.burstFrames.size()) + 1u;
        bool found{};
        for (std::uint32_t offset = 0u; offset < frameCount; ++offset) {
            const std::uint32_t candidate = (productionLastSlot.load(std::memory_order_relaxed) + 1u + offset) % frameCount;
            auto pair = productionFrame(candidate);
            auto flip = productionFlip(candidate);
            if (!pair.owner || !pair.presenter || !flip || productionReadyPolling[candidate] || productionPending[candidate].active || !pair.owner->ready() || !flip->readyForSubmit()) continue;
            selectedOwner = std::move(pair.owner);
            selectedPresenter = std::move(pair.presenter);
            selectedFlip = std::move(flip);
            burstIndex = candidate;
            found = true;
            break;
        }
        if (!found) { productionSkippedBusy.fetch_add(1u, std::memory_order_relaxed); winshipping_ps4_production_busy_trace.noReadySlot.fetch_add(1u, std::memory_order_relaxed); recordProductionPass(NativeProductionPassReason::NoReadySlot); trace.dispatchStage = NativeGnmDispatchStage::OwnerUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
    }
    if (burst) {
        if (!exactBurstSurface(surface)) { trace.dispatchStage = NativeGnmDispatchStage::SurfaceUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
        if (surface.index == 0u) {
            winshipping_ps4_gnm_burst_trace.surfaceAddress0.store(surface.address, std::memory_order_relaxed);
            winshipping_ps4_gnm_burst_trace.surfaceHandle0.store(surface.handle, std::memory_order_relaxed);
            winshipping_ps4_gnm_burst_trace.surfaceGeneration0.store(surface.generation, std::memory_order_release);
        } else if (surface.index == 1u) {
            winshipping_ps4_gnm_burst_trace.surfaceAddress1.store(surface.address, std::memory_order_relaxed);
            winshipping_ps4_gnm_burst_trace.surfaceHandle1.store(surface.handle, std::memory_order_relaxed);
            winshipping_ps4_gnm_burst_trace.surfaceGeneration1.store(surface.generation, std::memory_order_release);
        }
        const std::uint64_t now = burstNanoseconds();
        std::uint64_t first = firstBurstEligibleNs.load(std::memory_order_acquire);
        if (!first) {
            std::uint64_t empty{};
            if (firstBurstEligibleNs.compare_exchange_strong(empty, now, std::memory_order_acq_rel, std::memory_order_acquire)) {
                first = now;
                winshipping_ps4_gnm_burst_trace.firstEligibleNs.store(now, std::memory_order_release);
                winshipping_ps4_gnm_burst_trace.stage.store(2u, std::memory_order_release);
            } else first = empty;
        }
        const std::uint64_t elapsed = now >= first ? now - first : 0u;
        const std::uint64_t delayedNs = static_cast<std::uint64_t>(configuration.burstDelaySeconds) * 1000000000ull;
        if (burstExpired.load(std::memory_order_acquire) || (now >= first && elapsed >= delayedNs + 3000000000ull)) {
            expireBurst();
            trace.dispatchStage = NativeGnmDispatchStage::GateUnavailable;
            return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false);
        }
        if (now < first || elapsed < delayedNs) {
            winshipping_ps4_gnm_burst_trace.delayPasses.fetch_add(1u, std::memory_order_relaxed);
            trace.dispatchStage = NativeGnmDispatchStage::GateUnavailable;
            return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false);
        }
        burstIndex = nextBurstFrame.load(std::memory_order_acquire);
        if (burstIndex > configuration.burstFrames.size()) { trace.dispatchStage = NativeGnmDispatchStage::OwnerUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
        if (burstIndex) {
            selectedOwner = configuration.burstFrames[burstIndex - 1u].owner;
            selectedPresenter = configuration.burstFrames[burstIndex - 1u].presenter;
        }
    }
    if (!selectedOwner->ready()) { if (production) recordProductionPass(NativeProductionPassReason::OwnerUnavailable); trace.dispatchStage = NativeGnmDispatchStage::OwnerUnavailable; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
    State armed = State::Armed;
    if (!state.compare_exchange_strong(armed, State::Dispatching, std::memory_order_acq_rel, std::memory_order_acquire)) { if (production) recordProductionPass(NativeProductionPassReason::StateBusy); trace.dispatchStage = NativeGnmDispatchStage::DispatchBusy; return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false); }
    if (burst) {
        const std::uint64_t now = burstNanoseconds();
        const std::uint64_t first = firstBurstEligibleNs.load(std::memory_order_acquire);
        if (burstExpired.load(std::memory_order_acquire) || !first || now < first || now - first >= static_cast<std::uint64_t>(configuration.burstDelaySeconds) * 1000000000ull + 3000000000ull) {
            expireBurst();
            state.store(State::Used, std::memory_order_release);
            trace.dispatchStage = NativeGnmDispatchStage::GateUnavailable;
            return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false);
        }
    }
    const bool verifiedTerminal = configuration.mode == NativeIntegratedGnmMode::VerifiedTerminal;
    GnmMemoryView terminalView{};
    std::uint64_t token{};
    if (verifiedTerminal) {
        terminalView = configuration.terminalFence->view();
        token = nextTerminalToken.fetch_add(1u, std::memory_order_acq_rel);
        if (!terminalView.cpuAddress || !terminalView.gpuAddress || token > std::numeric_limits<std::uint32_t>::max()) {
            state.store(State::Armed, std::memory_order_release);
            trace.dispatchStage = NativeGnmDispatchStage::TerminalSetupUnavailable;
            return finish(forward(target, call), GnmSubmitAdapterPath::PassThrough, false);
        }
    }
    GnmSubmitAdapterRequest request{};
    request.call = call;
    request.original = {&target, callOriginal};
    // Recheck immediately before the modified native call. This narrows the
    // window but cannot serialize a third-party import-slot change.
    AttemptContext attempt{&configuration, selectedOwner.get(), selectedFlip.get(), production, false};
    request.attempt = {&attempt, markAttemptedWithVideoOutGate, firstUseEligibleWithVideoOutGate};
    request.reentry = &reentry;
    request.reads = makeNativeGnmSubmitReadOps();
    request.registrations = configuration.registrations.get();
    request.presenter = selectedPresenter.get();
    request.resources = selectedOwner->resources();
    request.writes = selectedOwner->writeOps();
    request.shader = configuration.shader;
    request.slot = configuration.slot;
    request.descriptorPolicy = configuration.descriptorPolicy;
    if (verifiedTerminal) {
        request.terminalFence = {terminalView.gpuAddress, static_cast<std::uint32_t>(token)};
        request.terminalOps = {&configuration, armTerminal, cancelTerminalBeforeAttempt, markTerminalAttempted, markTerminalReturned};
        if (configuration.terminalTailReads.readable && configuration.terminalTailReads.read) request.observationOps = {&configuration, beginTerminalObservation, afterTerminalOriginal};
    } else request.requireExistingTerminalTail = true;
    request.allowRetiredExistingTail = production;
    request.reusePublishedPixels = production;
    request.completedGpuSerial = production && !selectedOwner->firstUseEligible() ? productionLastSerial.load(std::memory_order_acquire) : configuration.completedGpuSerial;
    request.completedGpuSerialVerified = production && !selectedOwner->firstUseEligible() ? request.completedGpuSerial != 0u : configuration.completedGpuSerialVerified;
    trace.dispatchStage = NativeGnmDispatchStage::AdapterCalled;
    if (burst) {
        if (!winshipping_ps4_gnm_burst_trace.firstAttemptNs.load(std::memory_order_acquire)) winshipping_ps4_gnm_burst_trace.firstAttemptNs.store(burstNanoseconds(), std::memory_order_release);
        winshipping_ps4_gnm_burst_trace.stage.store(3u, std::memory_order_release);
        winshipping_ps4_gnm_burst_trace.adapterCalls.fetch_add(1u, std::memory_order_relaxed);
    }
    GnmSubmitAdapterDiagnostic burstDiagnostic{};
    GnmSubmitAdapterDiagnostic productionDiagnostic{};
    request.diagnostic = production ? &productionDiagnostic : burst ? &burstDiagnostic : traceSlot ? &trace.adapter : nullptr;
    const GnmSubmitAdapterResult result = submitIntegratedGnm(request);
    if (production) {
        if (traceSlot) trace.adapter = productionDiagnostic;
        recordProductionAdapter(productionDiagnostic);
        if (result.path == GnmSubmitAdapterPath::PassThrough) recordProductionPass(NativeProductionPassReason::AdapterPassThrough);
        else if (result.path == GnmSubmitAdapterPath::PassThroughWithRetainedTicket) recordProductionPass(NativeProductionPassReason::AdapterRetainedTicket);
        else if (result.path == GnmSubmitAdapterPath::Rewritten && result.originalResult < 0) recordProductionPass(NativeProductionPassReason::ModifiedSubmitRejected);
        if (result.holdsTicket) {
            productionSubmitted.fetch_add(1u, std::memory_order_relaxed);
            productionLastFlipArg.store(flipArg, std::memory_order_relaxed);
            productionLastSlot.store(burstIndex, std::memory_order_relaxed);
            if (result.path == GnmSubmitAdapterPath::Rewritten && result.originalResult >= 0 && attempt.flipBegun && selectedFlip->noteAccepted(result.prepared.completionIdentity)) {
                std::lock_guard<std::mutex> lock(heldMutex);
                productionPending[burstIndex] = {result.prepared, {}, true};
                productionConsecutiveRebinds = 0u;
                productionAccepted.fetch_add(1u, std::memory_order_relaxed);
                productionSequence.fetch_add(2u, std::memory_order_release);
            } else {
                if (attempt.flipBegun) selectedFlip->noteRejected(result.prepared.completionIdentity);
                faultProduction(NativeProductionFaultReason::SubmitUnaccepted);
            }
        } else if (attempt.flipBegun) {
            selectedFlip->noteRejected(result.prepared.completionIdentity);
            faultProduction(NativeProductionFaultReason::SubmitWithoutTicket);
        }
    }
    if (burst) {
        if (traceSlot) trace.adapter = burstDiagnostic;
        winshipping_ps4_gnm_burst_trace.lastPath.store(static_cast<std::uint32_t>(result.path), std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastOriginalResult.store(result.originalResult, std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastAdapterStage.store(static_cast<std::uint32_t>(burstDiagnostic.stage), std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastTailError.store(static_cast<std::uint32_t>(burstDiagnostic.tailError), std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastPresenterError.store(static_cast<std::uint32_t>(burstDiagnostic.presenterError), std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastFrameError.store(static_cast<std::uint32_t>(burstDiagnostic.frameError), std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastCompositorError.store(burstDiagnostic.compositorError, std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastSlotError.store(burstDiagnostic.slotError, std::memory_order_relaxed);
        winshipping_ps4_gnm_burst_trace.lastOverlayError.store(static_cast<std::uint32_t>(burstDiagnostic.overlayError), std::memory_order_relaxed);
    }
    if (result.holdsTicket) {
        std::lock_guard<std::mutex> lock(heldMutex);
        heldPrepared = result.prepared;
        heldRewritten = result.path == GnmSubmitAdapterPath::Rewritten && result.originalResult >= 0;
        heldPathRewritten = result.path == GnmSubmitAdapterPath::Rewritten;
    }
    if (burst && result.holdsTicket) {
        const std::uint32_t next = burstIndex + 1u;
        nextBurstFrame.store(next, std::memory_order_release);
        winshipping_ps4_gnm_burst_trace.retainedPairs.store(next, std::memory_order_release);
        if (result.path == GnmSubmitAdapterPath::Rewritten) {
            winshipping_ps4_gnm_burst_trace.rewritten.fetch_add(1u, std::memory_order_relaxed);
            if (result.originalResult >= 0) {
                winshipping_ps4_gnm_burst_trace.accepted.fetch_add(1u, std::memory_order_relaxed);
                winshipping_ps4_gnm_burst_trace.lastSurfaceAddress.store(surface.address, std::memory_order_relaxed);
                winshipping_ps4_gnm_burst_trace.lastFenceAddress.store(result.prepared.resourceAddresses[3], std::memory_order_relaxed);
                winshipping_ps4_gnm_burst_trace.lastHandle.store(surface.handle, std::memory_order_relaxed);
                winshipping_ps4_gnm_burst_trace.lastIndex.store(surface.index, std::memory_order_relaxed);
                winshipping_ps4_gnm_burst_trace.lastAcceptedNs.store(burstNanoseconds(), std::memory_order_release);
            }
        }
        if (next > configuration.burstFrames.size()) {
            winshipping_ps4_gnm_burst_trace.exhausted.store(1u, std::memory_order_release);
            winshipping_ps4_gnm_burst_trace.stage.store(4u, std::memory_order_release);
        }
    }
    state.store(production ? State::Armed : burst && burstExpired.load(std::memory_order_acquire) ? State::Used : result.holdsTicket && (!burst || burstIndex + 1u > configuration.burstFrames.size()) ? State::Used : State::Armed, std::memory_order_release);
    if (burst && burstExpired.load(std::memory_order_acquire)) winshipping_ps4_gnm_burst_trace.stage.store(5u, std::memory_order_release);
    return finish(result.originalResult, result.path, result.holdsTicket);
}

}

bool prepareNativeIntegratedGnmCallback(const NativeIntegratedGnmSetup& setup, PassiveImportSnapshot& output) {
    output = {};
    if (!setup.mailbox || !setup.registrations || !setup.presenter || !setup.presenter->usesMailbox(*setup.mailbox) || !setup.owner || !setup.owner->ready() || !validTerminalSetup(setup) || !setup.videoOutGate.context || !setup.videoOutGate.allSlotsInstalled || !setup.shader.words || setup.shader.wordCount < 64u || setup.shader.wordCount > 4096u || !setup.shader.resource1 || !setup.shader.resource2) return false;
    if (setup.descriptorPolicy != GnmDescriptorPolicy::Conservative && (setup.descriptorPolicy != GnmDescriptorPolicy::ObservedNeoTarget || (setup.mode != NativeIntegratedGnmMode::ExistingGameTerminalOnce && setup.mode != NativeIntegratedGnmMode::ExistingGameTerminalBurst && setup.mode != NativeIntegratedGnmMode::ProductionRing))) return false;
    const bool burst = setup.mode == NativeIntegratedGnmMode::ExistingGameTerminalBurst;
    const bool production = setup.mode == NativeIntegratedGnmMode::ProductionRing;
    if (burst && (setup.descriptorPolicy != GnmDescriptorPolicy::ObservedNeoTarget || setup.burstFrames.empty() || setup.burstFrames.size() > 179u || setup.burstDelaySeconds > 120u)) return false;
    if (production && (setup.descriptorPolicy != GnmDescriptorPolicy::ObservedNeoTarget || setup.burstFrames.size() < 3u || setup.burstFrames.size() > 5u || !setup.productionFlip || setup.productionExtraFlips.size() != setup.burstFrames.size() || !setup.productionFlipOps.createQueue || !setup.productionFlipOps.addFlipEvent || !setup.productionFlipOps.deleteFlipEvent || !setup.productionFlipOps.deleteQueue || !setup.productionFlipOps.pollEvent || !setup.productionFlipOps.readStatus || setup.burstDelaySeconds || setup.burstClock.nowNs)) return false;
    if (!production && (!setup.productionExtraFlips.empty() || setup.productionFlip)) return false;
    if (!burst && !production && (!setup.burstFrames.empty() || setup.burstDelaySeconds || setup.burstClock.nowNs)) return false;
    if (setup.mode == NativeIntegratedGnmMode::ExistingGameTerminalOnce || burst || production) {
        if (setup.completedGpuSerial || setup.completedGpuSerialVerified || setup.owner->processLifetimePinned() || !setup.owner->firstUseEligible() || !setup.presenter->firstUseEligible()) return false;
    } else if (!setup.completedGpuSerialVerified) return false;
    for (const auto& frame : setup.burstFrames) {
        if (!frame.owner || !frame.presenter || frame.owner.get() == setup.owner.get() || frame.presenter.get() == setup.presenter.get() || !frame.owner->ready() || frame.owner->processLifetimePinned() || !frame.owner->firstUseEligible() || !frame.presenter->firstUseEligible() || !frame.presenter->usesMailbox(*setup.mailbox)) return false;
    }
    if (production) {
        for (std::size_t index = 0u; index < setup.productionExtraFlips.size(); ++index) {
            if (!setup.productionExtraFlips[index] || setup.productionExtraFlips[index].get() == setup.productionFlip.get()) return false;
            for (std::size_t previous = 0u; previous < index; ++previous) {
                if (setup.productionExtraFlips[index].get() == setup.productionExtraFlips[previous].get()) return false;
            }
        }
    }
    if ((burst || production) && !distinctFrameRanges(setup)) return false;
    State idle = State::Idle;
    if (!state.compare_exchange_strong(idle, State::Preparing, std::memory_order_acq_rel, std::memory_order_acquire)) return false;
    PassiveImportSnapshot inspected{};
    if (!inspectNativeGnmSubmitAndFlipImport(&winshipping_ps4_integrated_gnm_submit, inspected) || !inspected.originalTarget || inspected.originalTarget == inspected.callbackAddress) {
        state.store(State::Idle, std::memory_order_release);
        return false;
    }
    try { shaderWords.assign(setup.shader.words, setup.shader.words + setup.shader.wordCount); }
    catch (...) { state.store(State::Idle, std::memory_order_release); return false; }
    if (!setup.owner->pinProcessLifetime()) { state.store(State::Idle, std::memory_order_release); return false; }
    for (const auto& frame : setup.burstFrames) {
        if (!frame.owner->pinProcessLifetime()) { state.store(State::Idle, std::memory_order_release); return false; }
    }
    try { configuration = setup; }
    catch (...) { state.store(State::Idle, std::memory_order_release); return false; }
    nextBurstFrame.store(0u, std::memory_order_release);
    firstBurstEligibleNs.store(0u, std::memory_order_release);
    burstExpired.store(false, std::memory_order_release);
    productionSurface = {};
    for (auto& pending : productionPending) pending = {};
    productionReadyPolling = {};
    productionReadyPollCursor = 0u;
    productionConsecutiveRebinds = 0u;
    productionFaulted.store(false, std::memory_order_release);
    winshipping_ps4_production_fault_trace.lastReason.store(0u, std::memory_order_release);
    winshipping_ps4_production_fault_trace.preSubmitRebinds.store(0u, std::memory_order_release);
    productionSequence.store(2u, std::memory_order_release);
    productionSubmitted.store(0u, std::memory_order_release);
    productionAccepted.store(0u, std::memory_order_release);
    productionRetired.store(0u, std::memory_order_release);
    productionSkippedNoSurface.store(0u, std::memory_order_release);
    productionSkippedBusy.store(0u, std::memory_order_release);
    winshipping_ps4_production_busy_trace.dispatchLock.store(0u, std::memory_order_release);
    winshipping_ps4_production_busy_trace.heldLock.store(0u, std::memory_order_release);
    winshipping_ps4_production_busy_trace.surfaceMismatch.store(0u, std::memory_order_release);
    winshipping_ps4_production_busy_trace.noReadySlot.store(0u, std::memory_order_release);
    productionAmbiguous.store(0u, std::memory_order_release);
    productionLastSerial.store(0u, std::memory_order_release);
    productionLastFlipArg.store(0u, std::memory_order_release);
    productionLastSlot.store(0u, std::memory_order_release);
    winshipping_ps4_production_pass_trace.callbacks.store(0u, std::memory_order_release);
    winshipping_ps4_production_pass_trace.highestSeenFlipArg.store(0u, std::memory_order_release);
    for (auto& count : winshipping_ps4_production_pass_trace.reasons) count.store(0u, std::memory_order_release);
    for (auto& count : winshipping_ps4_production_pass_trace.adapterStages) count.store(0u, std::memory_order_release);
    for (auto& count : winshipping_ps4_production_pass_trace.presenterErrors) count.store(0u, std::memory_order_release);
    winshipping_ps4_gnm_burst_trace.targetFrames.store(burst ? static_cast<std::uint32_t>(setup.burstFrames.size()) + 1u : 0u, std::memory_order_release);
    if (burst) winshipping_ps4_gnm_burst_trace.stage.store(1u, std::memory_order_release);
    configuration.shader.words = shaderWords.data();
    original.store(reinterpret_cast<NativeSubmit>(static_cast<std::uintptr_t>(inspected.originalTarget)), std::memory_order_release);
    output = inspected;
    productionConfigured.store(production, std::memory_order_release);
    state.store(State::Armed, std::memory_order_release);
    return true;
}

std::optional<GnmPreparedPresent> snapshotNativeIntegratedGnmHeldPresent() {
    if (state.load(std::memory_order_acquire) != State::Used) return std::nullopt;
    std::lock_guard<std::mutex> lock(heldMutex);
    if (state.load(std::memory_order_acquire) != State::Used) return std::nullopt;
    return heldPrepared;
}

std::optional<NativeGnmTerminalObservationReport> pollNativeIntegratedGnmTerminalObservation() {
    if (state.load(std::memory_order_acquire) != State::Used) return std::nullopt;
    std::lock_guard<std::mutex> lock(heldMutex);
    if (state.load(std::memory_order_acquire) != State::Used || !heldPathRewritten || !observationBegun) return std::nullopt;
    return heldObservation.pollAfterOriginal(heldRewritten);
}

bool rearmNativeIntegratedGnmCallback(const GnmTerminalCompletionProof& proof, const GnmPresenterRetirementReceipt& receipt) {
    if (state.load(std::memory_order_acquire) != State::Used || configuration.mode != NativeIntegratedGnmMode::VerifiedTerminal) return false;
    State used = State::Used;
    if (!state.compare_exchange_strong(used, State::Preparing, std::memory_order_acq_rel, std::memory_order_acquire)) return false;
    std::lock_guard<std::mutex> lock(heldMutex);
    const bool matching = heldRewritten && proof.matches(heldPrepared.completionIdentity) && proof.matchesTerminalFence(heldPrepared.terminalFence.address, heldPrepared.terminalFence.token) && receipt.matches(heldPrepared.completionIdentity) && configuration.videoOutGate.allSlotsInstalled && configuration.videoOutGate.allSlotsInstalled(configuration.videoOutGate.context.get());
    if (!matching || !configuration.terminalFence->resetAfterVerifiedTerminal(proof) || !configuration.owner->completeVerifiedTerminal(proof, receipt)) { state.store(State::Used, std::memory_order_release); return false; }
    heldPrepared = {};
    heldRewritten = false;
    heldPathRewritten = false;
    observationBegun = false;
    heldObservation = {};
    state.store(State::Armed, std::memory_order_release);
    return true;
}

bool pollNativeProductionGnmCompletion() {
    if (configuration.mode != NativeIntegratedGnmMode::ProductionRing || state.load(std::memory_order_acquire) == State::Idle || productionFaulted.load(std::memory_order_acquire)) return false;
    if (productionPollActive.test_and_set(std::memory_order_acquire)) return false;
    struct PollLease { ~PollLease() { productionPollActive.clear(std::memory_order_release); } } pollLease;
    std::array<std::shared_ptr<NativeFlipEventCompletion>, 6u> pendingFlips{};
    std::array<NativeFlipPollResult, 6u> results{};
    std::array<bool, 6u> sampled{};
    std::shared_ptr<NativeFlipEventCompletion> readyFlip;
    std::uint32_t readyIndex{6u};
    std::uint32_t frameCount{};
    {
        std::unique_lock<std::mutex> dispatchLock(productionDispatchMutex, std::try_to_lock);
        if (!dispatchLock.owns_lock()) return false;
        std::unique_lock<std::mutex> lock(heldMutex, std::try_to_lock);
        if (!lock.owns_lock() || productionFaulted.load(std::memory_order_acquire) || !configuration.productionFlip || !productionSurface.generation) return false;
        if (!configuration.registrations->stillCurrentBlocking(productionSurface)) {
            if (rebindWhenIdle(NativeProductionFaultReason::RegistrationChanged)) return false;
            faultProduction(NativeProductionFaultReason::RegistrationChanged);
            return false;
        }
        frameCount = static_cast<std::uint32_t>(configuration.burstFrames.size()) + 1u;
        bool needsArm{};
        for (std::uint32_t index = 0u; index < frameCount; ++index) {
            const auto flip = productionFlip(index);
            if (!flip) { faultProduction(NativeProductionFaultReason::PairUnavailable); return false; }
            if (!flip->latestStatus()) needsArm = true;
        }
        if (needsArm) {
            if (productionPendingCount()) { faultProduction(NativeProductionFaultReason::FlipArmFailed); return false; }
            NativeFlipStatus baseline{};
            if (!configuration.productionFlipOps.readStatus || !configuration.productionFlipOps.readStatus(configuration.productionFlipOps.context, productionSurface.handle, baseline)) return false;
            for (std::uint32_t index = 0u; index < frameCount; ++index) {
                const auto flip = productionFlip(index);
                if (flip->latestStatus()) continue;
                if (!flip->arm(productionSurface.handle, productionSurface.generation, baseline, configuration.productionFlipOps)) {
                    if (rebindWhenIdle(NativeProductionFaultReason::FlipArmFailed)) return false;
                    faultProduction(NativeProductionFaultReason::FlipArmFailed);
                    return false;
                }
            }
            productionSequence.fetch_add(2u, std::memory_order_release);
            return true;
        }
        for (std::uint32_t offset = 0u; offset < frameCount; ++offset) {
            const std::uint32_t index = (productionReadyPollCursor + offset) % frameCount;
            if (productionPending[index].active || productionReadyPolling[index]) continue;
            readyFlip = productionFlip(index);
            readyIndex = index;
            productionReadyPolling[index] = true;
            productionReadyPollCursor = (index + 1u) % frameCount;
            break;
        }
        for (std::uint32_t index = 0u; index < frameCount; ++index) {
            if (productionPending[index].active) pendingFlips[index] = productionFlip(index);
        }
    }
    try {
        if (readyFlip) {
            results[readyIndex] = readyFlip->poll(steadyNanoseconds());
            sampled[readyIndex] = true;
        }
        for (std::uint32_t index = 0u; index < frameCount; ++index) {
            if (!pendingFlips[index]) continue;
            results[index] = pendingFlips[index]->poll(steadyNanoseconds());
            sampled[index] = true;
        }
    } catch (...) {
        std::lock_guard<std::mutex> dispatchLock(productionDispatchMutex);
        std::lock_guard<std::mutex> lock(heldMutex);
        if (readyIndex < productionReadyPolling.size()) productionReadyPolling[readyIndex] = false;
        faultProduction(NativeProductionFaultReason::FlipPollUnknown);
        return false;
    }
    std::unique_lock<std::mutex> dispatchLock(productionDispatchMutex);
    std::unique_lock<std::mutex> lock(heldMutex);
    if (readyIndex < productionReadyPolling.size()) productionReadyPolling[readyIndex] = false;
    if (configuration.mode != NativeIntegratedGnmMode::ProductionRing || state.load(std::memory_order_acquire) == State::Idle || productionFaulted.load(std::memory_order_acquire)) return false;
    if (!configuration.registrations->stillCurrentBlocking(productionSurface)) {
        if (rebindWhenIdle(NativeProductionFaultReason::RegistrationChanged)) return false;
        faultProduction(NativeProductionFaultReason::RegistrationChanged);
        return false;
    }
    bool progressed{};
    for (std::uint32_t index = 0u; index < frameCount; ++index) {
        if (!sampled[index]) continue;
        const auto flip = productionFlip(index);
        auto& pending = productionPending[index];
        const NativeFlipPollResult polled = results[index];
        if (polled == NativeFlipPollResult::Ambiguous) {
            const NativeProductionFaultReason reason = flipPollFaultReason(flip->lastPollFault());
            if (rebindWhenIdle(reason)) return false;
            faultProduction(reason);
            return false;
        }
        if (polled == NativeFlipPollResult::Candidate) {
            if (!pending.active || pending.candidate) { faultProduction(NativeProductionFaultReason::CandidateWithoutPending); return false; }
            pending.candidate = flip->takeCompletion(pending.prepared.completionIdentity);
            if (!pending.candidate) { faultProduction(NativeProductionFaultReason::CandidateUnavailable); return false; }
            productionSequence.fetch_add(2u, std::memory_order_release);
        }
        if (polled != NativeFlipPollResult::NoEvent) progressed = true;
        if (!pending.candidate) continue;
        const std::uint64_t now = steadyNanoseconds();
        if (now < pending.candidate->observedNs) { faultProduction(NativeProductionFaultReason::CandidateClockRegressed); return false; }
        const auto later = flip->latestConsumedEvent();
        if (!later || later->handle != pending.candidate->handle || later->registrationGeneration != pending.candidate->registrationGeneration || later->serial <= pending.candidate->eventSerial || later->flipArg <= pending.candidate->flipArg || now - pending.candidate->observedNs < 1000000ull) continue;
        auto pair = productionFrame(index);
        if (!pair.owner || !pair.presenter) { faultProduction(NativeProductionFaultReason::PairUnavailable); return false; }
        const GnmPreparedPresent prepared = pending.prepared;
        const NativeFlipCompletionCandidate candidate = *pending.candidate;
        lock.unlock();
        dispatchLock.unlock();
        const GnmMemoryView fence = pair.owner->submittedFence(prepared.completionIdentity);
        GnmSubmitReadOps protectedReads = makeNativeGnmSubmitReadOps();
        const GnmCompletionSample completion = sampleGnmCompletion(prepared, fence, {&protectedReads, productionFenceReadable, productionFenceAcquire64});
        dispatchLock.lock();
        lock.lock();
        if (configuration.mode != NativeIntegratedGnmMode::ProductionRing || state.load(std::memory_order_acquire) == State::Idle || productionFaulted.load(std::memory_order_acquire)) return false;
        if (!configuration.registrations->stillCurrentBlocking(productionSurface)) { faultProduction(NativeProductionFaultReason::RegistrationChanged); return false; }
        if (!pending.active || !pending.candidate || !sameGnmCompletionIdentity(pending.prepared.completionIdentity, prepared.completionIdentity) || !sameGnmCompletionIdentity(pending.candidate->identity, candidate.identity) || pending.candidate->eventSerial != candidate.eventSerial) { faultProduction(NativeProductionFaultReason::CandidateUnavailable); return false; }
        if (completion.error == GnmCompletionSampleError::Pending) continue;
        if (!completion) { faultProduction(NativeProductionFaultReason::FenceInvalid); return false; }
        const auto receipt = pair.presenter->retireAfterFlip(prepared, candidate, completion.verifiedLabel);
        if (!receipt || !pair.owner->completeAfterFlip(candidate, *receipt)) { faultProduction(NativeProductionFaultReason::RetirementFailed); return false; }
        pending = {};
        const std::uint64_t retired = productionRetired.fetch_add(1u, std::memory_order_relaxed) + 1u;
        productionLastSerial.store(retired, std::memory_order_release);
        productionSequence.fetch_add(2u, std::memory_order_release);
        progressed = true;
    }
    return progressed;
}

NativeProductionGnmStatus snapshotNativeProductionGnmStatus() {
    NativeProductionGnmStatus result{};
    std::lock_guard<std::mutex> lock(heldMutex);
    result.armed = configuration.mode == NativeIntegratedGnmMode::ProductionRing && state.load(std::memory_order_acquire) == State::Armed;
    result.faulted = productionFaulted.load(std::memory_order_acquire);
    result.lastFaultReason = static_cast<NativeProductionFaultReason>(winshipping_ps4_production_fault_trace.lastReason.load(std::memory_order_acquire));
    result.pendingSlots = productionPendingCount();
    result.submitted = productionSubmitted.load(std::memory_order_acquire);
    result.accepted = productionAccepted.load(std::memory_order_acquire);
    result.retired = productionRetired.load(std::memory_order_acquire);
    result.skippedNoSurface = productionSkippedNoSurface.load(std::memory_order_acquire);
    result.skippedBusy = productionSkippedBusy.load(std::memory_order_acquire);
    result.skippedDispatchLock = winshipping_ps4_production_busy_trace.dispatchLock.load(std::memory_order_acquire);
    result.skippedHeldLock = winshipping_ps4_production_busy_trace.heldLock.load(std::memory_order_acquire);
    result.skippedSurfaceMismatch = winshipping_ps4_production_busy_trace.surfaceMismatch.load(std::memory_order_acquire);
    result.skippedNoReadySlot = winshipping_ps4_production_busy_trace.noReadySlot.load(std::memory_order_acquire);
    result.completionAmbiguous = productionAmbiguous.load(std::memory_order_acquire);
    result.lastCompletionSerial = productionLastSerial.load(std::memory_order_acquire);
    result.lastFlipArg = productionLastFlipArg.load(std::memory_order_acquire);
    result.lastSlot = productionLastSlot.load(std::memory_order_acquire);
    result.sequence = productionSequence.load(std::memory_order_acquire);
    result.coherentCompletionAvailable = result.retired > 0u && result.lastCompletionSerial > 0u;
    if (!result.armed || result.faulted || !productionSurface.generation || !configuration.productionFlip || !configuration.registrations || !configuration.registrations->stillCurrentBlocking(productionSurface)) return result;
    const std::uint32_t count = static_cast<std::uint32_t>(configuration.burstFrames.size()) + 1u;
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto pair = productionFrame(index);
        const auto flip = productionFlip(index);
        if (!pair.owner || !pair.presenter || !flip || !pair.owner->processLifetimePinned()) return result;
        if (!productionReadyPolling[index] && !productionPending[index].active && pair.owner->ready() && flip->readyForSubmit()) ++result.readySlots;
    }
    result.initialSubmissionReady = result.readySlots > 0u;
    return result;
}

}

extern "C" std::int32_t winshipping_ps4_integrated_gnm_submit(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg) { return Winshipping::Ps4::Ingame::dispatch(count, direct, directBytes, compute, computeBytes, handle, index, flipMode, flipArg); }
