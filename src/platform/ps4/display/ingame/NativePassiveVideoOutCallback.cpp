#include "platform/ps4/display/ingame/NativePassiveVideoOutCallback.hpp"

#include "platform/ps4/display/ingame/NativeFirstDisplayEvents.hpp"
#include "platform/ps4/display/ingame/PassiveVideoOutObserver.hpp"
#include "platform/ps4/display/ingame/VideoOutRegistrationAdapter.hpp"
#include "platform/ps4/display/ingame/VideoOutSurfaceVerifier.hpp"

#include <atomic>
#include <cstddef>
#include <memory>
#include <type_traits>

extern "C" {
__attribute__((visibility("default"))) std::atomic<std::uint32_t> winshipping_ps4_videoout_prep_diagnostic{0u};
}

namespace Winshipping::Ps4::Ingame {
namespace {

using NativeRegister = decltype(&sceVideoOutRegisterBuffers);
using NativeUnregister = decltype(&sceVideoOutUnregisterBuffers);
using NativeClose = decltype(&sceVideoOutClose);
static_assert(std::is_same_v<NativeRegister, decltype(&winshipping_ps4_passive_videoout_register)>);
static_assert(std::is_same_v<NativeUnregister, decltype(&winshipping_ps4_passive_videoout_unregister)>);
static_assert(std::is_same_v<NativeClose, decltype(&winshipping_ps4_passive_videoout_close)>);
static_assert(sizeof(OrbisVideoOutBufferAttribute) == sizeof(VideoOutBufferAttributes));
static_assert(offsetof(OrbisVideoOutBufferAttribute, format) == offsetof(VideoOutBufferAttributes, pixelFormat));
static_assert(offsetof(OrbisVideoOutBufferAttribute, tmode) == offsetof(VideoOutBufferAttributes, tilingMode));
static_assert(offsetof(OrbisVideoOutBufferAttribute, aspect) == offsetof(VideoOutBufferAttributes, aspect));
static_assert(offsetof(OrbisVideoOutBufferAttribute, width) == offsetof(VideoOutBufferAttributes, width));
static_assert(offsetof(OrbisVideoOutBufferAttribute, height) == offsetof(VideoOutBufferAttributes, height));
static_assert(offsetof(OrbisVideoOutBufferAttribute, pixelPitch) == offsetof(VideoOutBufferAttributes, pixelPitch));
static_assert(offsetof(OrbisVideoOutBufferAttribute, reserved) == offsetof(VideoOutBufferAttributes, reserved));

enum class PreparationState : std::uint8_t { Idle, Preparing, Ready };
static_assert(std::atomic<PreparationState>::is_always_lock_free);

struct RegisterContext {
    NativeRegister target{};
    void* const* addresses{};
    const OrbisVideoOutBufferAttribute* attributes{};
};

std::atomic<PreparationState> preparation{PreparationState::Idle};
NativeRegister originalRegister{};
NativeUnregister originalUnregister{};
NativeClose originalClose{};
GpuMode gpuMode{GpuMode::Unknown};
VideoOutRegistrationTracker defaultRegistrations;
std::shared_ptr<VideoOutRegistrationTracker> ownedRegistrations;
VideoOutRegistrationTracker* registrations{&defaultRegistrations};

bool sameRegion(const ImportRegion& left, const ImportRegion& right) { return left.begin == right.begin && left.end == right.end && left.protection == right.protection; }

bool sameModule(const ImportModule& left, const ImportModule& right) {
    if (left.handle != right.handle || left.name != right.name || left.fingerprint != right.fingerprint || left.segmentCount != right.segmentCount) return false;
    for (std::size_t index = 0; index < left.segments.size(); ++index) {
        if (!sameRegion(left.segments[index], right.segments[index])) return false;
    }
    return true;
}

bool sameProcessAndModules(const PassiveImportSnapshot& registration, const PassiveImportSnapshot& unregistration) { return registration.pid == unregistration.pid && registration.imageBase == unregistration.imageBase && registration.slot && unregistration.slot && registration.slot != unregistration.slot && registration.originalTarget && unregistration.originalTarget && registration.originalTarget != registration.callbackAddress && unregistration.originalTarget != unregistration.callbackAddress && sameModule(registration.executable, unregistration.executable) && sameModule(registration.library, unregistration.library) && sameModule(registration.callbackModule, unregistration.callbackModule); }

void recordPreparation(NativeVideoOutPreparationStage stage, NativePassiveImportDiagnostic diagnostic = {}) noexcept { winshipping_ps4_videoout_prep_diagnostic.store(encodeNativeVideoOutPreparationDiagnostic(stage, diagnostic), std::memory_order_release); }

std::int32_t callOriginalRegister(void* raw, const PassiveVideoOutRegisterArgs& args) {
    const auto& context = *static_cast<RegisterContext*>(raw);
    return context.target(args.handle, args.startIndex, context.addresses, args.count, context.attributes);
}

std::int32_t callOriginalUnregister(void* raw, const PassiveVideoOutUnregisterArgs& args) { return (*static_cast<NativeUnregister*>(raw))(args.handle, args.group); }
std::int32_t callOriginalClose(void* raw, const PassiveVideoOutCloseArgs& args) { return (*static_cast<NativeClose*>(raw))(args.handle); }

std::int32_t dispatchRegister(std::int32_t handle, std::int32_t startIndex, void* const* addresses, std::int32_t count, const OrbisVideoOutBufferAttribute* attributes) {
    if (preparation.load(std::memory_order_acquire) != PreparationState::Ready || !originalRegister) return -1;
    const std::uint64_t traceOrder = firstVideoOutRegisterEvent.begin();
    const auto finish = [&](std::int32_t result, bool tracked) noexcept {
        if (traceOrder) firstVideoOutRegisterEvent.publish({NativeFirstDisplayEventKind::VideoOutRegister, traceOrder, handle, startIndex, count, result, tracked, false});
        return result;
    };
    // A modified submit may wait for work on this thread. Reject a conflicting mutation before forwarding or updating the tracker.
    auto lifetime = registrations->tryLockMutation();
    if (!registrations->mutationAllowed(lifetime)) return finish(-1, false);
    // Invalidate old state before the native call can replace a surface.
    const std::uint32_t epoch = registrations->beginRegister(handle);
    if (!epoch) return finish(originalRegister(handle, startIndex, addresses, count, attributes), false);
    RegisterContext context{originalRegister, addresses, attributes};
    const PassiveVideoOutRegisterArgs args{handle, startIndex, addresses, count, attributes, gpuMode, epoch};
    const PassiveVideoOutObservation observed = observePassiveVideoOutRegister(*registrations, args, {&context, callOriginalRegister}, makeNativeVideoOutRegistrationReadOps(), makeNativeVideoOutSurfaceProtectionOps());
    return finish(observed.originalResult, observed.registrationVerified);
}

std::int32_t dispatchUnregister(std::int32_t handle, int group) {
    if (preparation.load(std::memory_order_acquire) != PreparationState::Ready || !originalUnregister) return -1;
    auto lifetime = registrations->tryLockMutation();
    if (!registrations->mutationAllowed(lifetime)) return -1;
    // A second invalidation after the original call may clear other groups for
    // this handle. That is conservative until concurrent callback ordering is proven.
    registrations->observeUnregister(-1, handle, group);
    NativeUnregister target = originalUnregister;
    return observePassiveVideoOutUnregister(*registrations, {handle, group}, {&target, callOriginalUnregister}).originalResult;
}

std::int32_t dispatchClose(std::int32_t handle) {
    if (preparation.load(std::memory_order_acquire) != PreparationState::Ready || !originalClose) return -1;
    auto lifetime = registrations->tryLockMutation();
    if (!registrations->mutationAllowed(lifetime)) return -1;
    registrations->observeClose(-1, handle);
    NativeClose target = originalClose;
    return observePassiveVideoOutClose(*registrations, {handle}, {&target, callOriginalClose}).originalResult;
}

}

static bool prepareWithTracker(GpuMode verifiedGpuMode, VideoOutRegistrationTracker* tracker, std::shared_ptr<VideoOutRegistrationTracker> ownership, NativePassiveVideoOutImports& output) {
    output = {};
    if (!tracker || (verifiedGpuMode != GpuMode::Base && verifiedGpuMode != GpuMode::Neo)) { recordPreparation(NativeVideoOutPreparationStage::InvalidSetup); return false; }
    PreparationState idle = PreparationState::Idle;
    if (!preparation.compare_exchange_strong(idle, PreparationState::Preparing, std::memory_order_acq_rel, std::memory_order_acquire)) { recordPreparation(NativeVideoOutPreparationStage::Busy); return false; }
    NativePassiveVideoOutImports inspected{};
    NativePassiveImportDiagnostic diagnostic{};
    const auto reject = [&](NativeVideoOutPreparationStage stage) {
        recordPreparation(stage, diagnostic);
        preparation.store(PreparationState::Idle, std::memory_order_release);
        return false;
    };
    if (!inspectNativeVideoOutRegisterImport(&winshipping_ps4_passive_videoout_register, inspected.registration, diagnostic)) return reject(NativeVideoOutPreparationStage::RegisterInspection);
    if (!inspectNativeVideoOutUnregisterImport(&winshipping_ps4_passive_videoout_unregister, inspected.unregistration, diagnostic)) return reject(NativeVideoOutPreparationStage::UnregisterInspection);
    if (!inspectNativeVideoOutCloseImport(&winshipping_ps4_passive_videoout_close, inspected.closure, diagnostic)) return reject(NativeVideoOutPreparationStage::CloseInspection);
    diagnostic = {};
    if (!sameProcessAndModules(inspected.registration, inspected.unregistration)) return reject(NativeVideoOutPreparationStage::RegisterUnregisterMismatch);
    if (!sameProcessAndModules(inspected.registration, inspected.closure)) return reject(NativeVideoOutPreparationStage::RegisterCloseMismatch);
    if (!sameProcessAndModules(inspected.unregistration, inspected.closure)) return reject(NativeVideoOutPreparationStage::UnregisterCloseMismatch);
    originalRegister = reinterpret_cast<NativeRegister>(static_cast<std::uintptr_t>(inspected.registration.originalTarget));
    originalUnregister = reinterpret_cast<NativeUnregister>(static_cast<std::uintptr_t>(inspected.unregistration.originalTarget));
    originalClose = reinterpret_cast<NativeClose>(static_cast<std::uintptr_t>(inspected.closure.originalTarget));
    ownedRegistrations = std::move(ownership);
    registrations = tracker;
    gpuMode = verifiedGpuMode;
    output = inspected;
    preparation.store(PreparationState::Ready, std::memory_order_release);
    recordPreparation(NativeVideoOutPreparationStage::Prepared);
    return true;
}

bool prepareNativePassiveVideoOutCallbacks(GpuMode verifiedGpuMode, NativePassiveVideoOutImports& output) { return prepareWithTracker(verifiedGpuMode, &defaultRegistrations, {}, output); }

bool prepareNativePassiveVideoOutCallbacks(GpuMode verifiedGpuMode, std::shared_ptr<VideoOutRegistrationTracker> tracker, NativePassiveVideoOutImports& output) {
    VideoOutRegistrationTracker* const borrowed = tracker.get();
    return prepareWithTracker(verifiedGpuMode, borrowed, std::move(tracker), output);
}

bool tryNativePassiveVideoOutDiagnosticSnapshot(std::uint32_t handle, std::uint32_t index, RegisteredSurface& output) { return preparation.load(std::memory_order_acquire) == PreparationState::Ready && registrations->trySnapshot(handle, index, output); }

}

extern "C" std::int32_t winshipping_ps4_passive_videoout_register(std::int32_t handle, std::int32_t startIndex, void* const* addresses, std::int32_t count, const OrbisVideoOutBufferAttribute* attributes) { return Winshipping::Ps4::Ingame::dispatchRegister(handle, startIndex, addresses, count, attributes); }
extern "C" std::int32_t winshipping_ps4_passive_videoout_unregister(std::int32_t handle, int group) { return Winshipping::Ps4::Ingame::dispatchUnregister(handle, group); }
extern "C" std::int32_t winshipping_ps4_passive_videoout_close(std::int32_t handle) { return Winshipping::Ps4::Ingame::dispatchClose(handle); }
