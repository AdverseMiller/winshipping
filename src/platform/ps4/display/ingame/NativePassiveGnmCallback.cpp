#include "platform/ps4/display/ingame/NativePassiveGnmCallback.hpp"

#include "platform/ps4/display/ingame/NativeGnmSubmitReads.hpp"

#include <atomic>
#include <cstring>
#include <type_traits>

namespace Winshipping::Ps4::Ingame {
namespace {

using NativeSubmit = decltype(&sceGnmSubmitAndFlipCommandBuffers);
static_assert(sizeof(NativeSubmit) == sizeof(std::uint64_t));
static_assert(std::is_same_v<NativeSubmit, decltype(&winshipping_ps4_passive_gnm_submit)>);
static_assert(std::atomic<NativeSubmit>::is_always_lock_free);

enum class CaptureState : std::uint8_t { Idle, Requested, Capturing, Ready, Reading };
static_assert(std::atomic<CaptureState>::is_always_lock_free);
std::atomic<NativeSubmit> original{nullptr};
std::atomic<CaptureState> captureState{CaptureState::Idle};
PassiveGnmObservation captured;

std::int64_t signedFlipArg(std::uint64_t value) { std::int64_t result{}; std::memcpy(&result, &value, sizeof(result)); return result; }
std::uint64_t unsignedFlipArg(std::int64_t value) { std::uint64_t result{}; std::memcpy(&result, &value, sizeof(result)); return result; }

std::int32_t callOriginal(void* context, const GnmSubmitCall& call) {
    const auto target = *static_cast<NativeSubmit*>(context);
    return target(call.count, call.direct, call.directBytes, call.compute, call.computeBytes, call.handle, call.index, call.flipMode, unsignedFlipArg(call.flipArg));
}

std::int32_t dispatch(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg) {
    NativeSubmit target = original.load(std::memory_order_acquire);
    if (!target) return -1;
    if (captureState.load(std::memory_order_relaxed) != CaptureState::Requested) return target(count, direct, directBytes, compute, computeBytes, handle, index, flipMode, flipArg);
    CaptureState requested = CaptureState::Requested;
    if (!captureState.compare_exchange_strong(requested, CaptureState::Capturing, std::memory_order_acq_rel, std::memory_order_acquire)) return target(count, direct, directBytes, compute, computeBytes, handle, index, flipMode, flipArg);
    const GnmSubmitCall call{count, direct, directBytes, compute, computeBytes, handle, index, flipMode, signedFlipArg(flipArg)};
    const PassiveGnmObservation observation = observePassiveGnmSubmit(call, {&target, callOriginal}, makeNativeGnmSubmitReadOps(), true);
    captured = observation;
    captureState.store(CaptureState::Ready, std::memory_order_release);
    return observation.originalResult;
}

}

bool prepareNativePassiveGnmCallback(PassiveImportSnapshot& output) {
    output = {};
    if (original.load(std::memory_order_acquire)) return false;
    PassiveImportSnapshot inspected{};
    if (!inspectNativeGnmSubmitAndFlipImport(&winshipping_ps4_passive_gnm_submit, inspected)) return false;
    NativeSubmit target = reinterpret_cast<NativeSubmit>(static_cast<std::uintptr_t>(inspected.originalTarget));
    NativeSubmit empty = nullptr;
    if (!original.compare_exchange_strong(empty, target, std::memory_order_release, std::memory_order_relaxed)) return false;
    output = inspected;
    return true;
}

bool requestNativePassiveGnmCapture() {
    if (!original.load(std::memory_order_acquire)) return false;
    CaptureState idle = CaptureState::Idle;
    return captureState.compare_exchange_strong(idle, CaptureState::Requested, std::memory_order_acq_rel, std::memory_order_acquire);
}

bool takeNativePassiveGnmCapture(PassiveGnmObservation& output) {
    CaptureState ready = CaptureState::Ready;
    if (!captureState.compare_exchange_strong(ready, CaptureState::Reading, std::memory_order_acq_rel, std::memory_order_acquire)) return false;
    output = captured;
    captureState.store(CaptureState::Idle, std::memory_order_release);
    return true;
}

}

extern "C" std::int32_t winshipping_ps4_passive_gnm_submit(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg) { return Winshipping::Ps4::Ingame::dispatch(count, direct, directBytes, compute, computeBytes, handle, index, flipMode, flipArg); }
