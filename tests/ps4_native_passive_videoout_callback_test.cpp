#include "platform/ps4/display/ingame/NativePassiveVideoOutCallback.hpp"
#include "platform/ps4/display/ingame/NativeFirstDisplayEvents.hpp"
#include "platform/ps4/display/ingame/VideoOutRegistrationAdapter.hpp"
#include "platform/ps4/display/ingame/VideoOutSurfaceVerifier.hpp"

#include <array>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <future>
#include <memory>
#include <thread>
#include <type_traits>

namespace {

using namespace Winshipping::Ps4::Ingame;

static_assert(sizeof(OrbisVideoOutBufferAttribute) == sizeof(VideoOutBufferAttributes));
static_assert(std::is_standard_layout_v<OrbisVideoOutBufferAttribute>);

struct Fixture {
    static constexpr std::uintptr_t FirstSurface = 0x20000000u;
    static constexpr std::uintptr_t SecondSurface = 0x21000000u;
    static constexpr std::size_t SurfaceBytes = 1920u * 1088u * 4u;
    std::array<void*, 2> pointers{reinterpret_cast<void*>(FirstSurface), reinterpret_cast<void*>(SecondSurface)};
    OrbisVideoOutBufferAttribute attributes{static_cast<std::int32_t>(SdrTenBitVideoOutFormat), 0, 0, 1920, 1080, 1920, {0, 0}};
    std::int32_t registerResult{3};
    std::int32_t unregisterResult{};
    std::int32_t closeResult{};
    std::uint32_t registerCalls{};
    std::uint32_t unregisterCalls{};
    std::uint32_t closeCalls{};
    std::uint32_t copyCalls{};
    std::uint32_t protectionCalls{};
    bool denyCopy{};
    bool expectInvalidatedDuringOriginal{};
    bool closeDuringRegister{};
    bool registerDuringRegister{};
    std::uint32_t nestedPublishedGeneration{};
};

Fixture* active{};
bool allowRegisterInspection{};
bool allowUnregisterInspection{};
bool allowCloseInspection{};
bool mismatchProcess{};
std::uint32_t registerInspections{};
std::uint32_t unregisterInspections{};
std::uint32_t closeInspections{};

bool copy(void*, const void* source, void* output, std::size_t bytes) {
    assert(active);
    ++active->copyCalls;
    if (active->denyCopy) return false;
    if (source == active->pointers.data() && bytes == sizeof(active->pointers)) { std::memcpy(output, source, bytes); return true; }
    if (source == &active->attributes && bytes == sizeof(active->attributes)) { std::memcpy(output, source, bytes); return true; }
    return false;
}

std::int32_t query(void*, void* address, void** begin, void** end, std::int32_t* protection) {
    assert(active);
    ++active->protectionCalls;
    const auto cursor = reinterpret_cast<std::uintptr_t>(address);
    for (const std::uintptr_t surface : {Fixture::FirstSurface, Fixture::SecondSurface}) {
        if (cursor < surface || cursor >= surface + Fixture::SurfaceBytes) continue;
        *begin = reinterpret_cast<void*>(surface);
        *end = reinterpret_cast<void*>(surface + Fixture::SurfaceBytes);
        *protection = 0x33;
        return 0;
    }
    return -1;
}

std::int32_t originalRegister(std::int32_t handle, std::int32_t startIndex, void* const* addresses, std::int32_t count, const OrbisVideoOutBufferAttribute* attributes) {
    assert(active);
    assert(handle == 7 && startIndex == 0 && addresses == active->pointers.data() && count == 2 && attributes == &active->attributes);
    ++active->registerCalls;
    if (active->expectInvalidatedDuringOriginal) {
        RegisteredSurface surface{};
        assert(!tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    }
    if (active->closeDuringRegister) assert(winshipping_ps4_passive_videoout_close(7) == 0);
    if (active->registerDuringRegister) {
        active->registerDuringRegister = false;
        assert(winshipping_ps4_passive_videoout_register(handle, startIndex, addresses, count, attributes) == active->registerResult);
        RegisteredSurface nested{};
        assert(tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, nested));
        active->nestedPublishedGeneration = nested.generation;
    }
    return active->registerResult;
}

std::int32_t originalUnregister(std::int32_t handle, int group) {
    assert(active);
    assert(handle == 7 && group == 3);
    ++active->unregisterCalls;
    if (active->expectInvalidatedDuringOriginal) {
        RegisteredSurface surface{};
        assert(!tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    }
    return active->unregisterResult;
}

std::int32_t originalClose(std::int32_t handle) {
    assert(active && handle == 7);
    ++active->closeCalls;
    if (active->expectInvalidatedDuringOriginal) {
        RegisteredSurface surface{};
        assert(!tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    }
    return active->closeResult;
}

void fillInspection(PassiveImportSnapshot& output, std::uint64_t originalTarget, std::uint64_t callbackAddress) {
    output = {};
    output.pid = 42;
    output.imageBase = 0x400000u;
    output.originalTarget = originalTarget;
    output.callbackAddress = callbackAddress;
    output.executable.handle = 1;
    output.library.handle = 2;
    output.callbackModule.handle = 3;
    output.executable.name[0] = 'g';
    output.library.name[0] = 'v';
    output.callbackModule.name[0] = 'o';
    output.executable.segmentCount = 1;
    output.executable.segments[0] = {0x400000u, 0x500000u, 5u};
}

std::int32_t registerBuffers(Fixture& fixture) {
    active = &fixture;
    return winshipping_ps4_passive_videoout_register(7, 0, fixture.pointers.data(), 2, &fixture.attributes);
}

std::int32_t unregisterBuffers(Fixture& fixture) {
    active = &fixture;
    return winshipping_ps4_passive_videoout_unregister(7, 3);
}

std::int32_t closeOutput(Fixture& fixture) {
    active = &fixture;
    return winshipping_ps4_passive_videoout_close(7);
}

}

namespace Winshipping::Ps4::Ingame {

bool inspectNativeVideoOutRegisterImport(decltype(&sceVideoOutRegisterBuffers) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic) {
    ++registerInspections;
    assert(callback == &winshipping_ps4_passive_videoout_register);
    diagnostic = {};
    if (!allowRegisterInspection) { diagnostic.inspection = PassiveImportFailure::BuildMismatch; return false; }
    fillInspection(output, reinterpret_cast<std::uint64_t>(&originalRegister), reinterpret_cast<std::uint64_t>(callback));
    output.slot = 0x400100u;
    return true;
}

bool inspectNativeVideoOutUnregisterImport(decltype(&sceVideoOutUnregisterBuffers) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic) {
    ++unregisterInspections;
    assert(callback == &winshipping_ps4_passive_videoout_unregister);
    diagnostic = {};
    if (!allowUnregisterInspection) { diagnostic.inspection = PassiveImportFailure::ThunkMismatch; return false; }
    fillInspection(output, reinterpret_cast<std::uint64_t>(&originalUnregister), reinterpret_cast<std::uint64_t>(callback));
    output.slot = 0x400108u;
    if (mismatchProcess) ++output.pid;
    return true;
}

bool inspectNativeVideoOutCloseImport(decltype(&sceVideoOutClose) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic) {
    ++closeInspections;
    assert(callback == &winshipping_ps4_passive_videoout_close);
    diagnostic = {};
    if (!allowCloseInspection) { diagnostic.inspection = PassiveImportFailure::TargetOffsetMismatch; return false; }
    fillInspection(output, reinterpret_cast<std::uint64_t>(&originalClose), reinterpret_cast<std::uint64_t>(callback));
    output.slot = 0x400110u;
    if (mismatchProcess) ++output.pid;
    return true;
}

VideoOutRegistrationReadOps makeNativeVideoOutRegistrationReadOps() { return {nullptr, copy}; }
VideoOutSurfaceProtectionOps makeNativeVideoOutSurfaceProtectionOps() { return {nullptr, query}; }

}

int main() {
    Fixture fixture;
    NativePassiveVideoOutImports imports{};
    RegisteredSurface surface{};
    NativeFirstDisplayEvent firstRegister{};
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::NotAttempted));
    assert(!firstVideoOutRegisterEvent.snapshot(firstRegister));
    assert(registerBuffers(fixture) == -1 && fixture.registerCalls == 0u);
    assert(!firstVideoOutRegisterEvent.snapshot(firstRegister));
    assert(unregisterBuffers(fixture) == -1 && fixture.unregisterCalls == 0u);
    assert(closeOutput(fixture) == -1 && fixture.closeCalls == 0u);
    assert(!prepareNativePassiveVideoOutCallbacks(GpuMode::Unknown, imports) && registerInspections == 0u);
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::InvalidSetup));
    assert(!prepareNativePassiveVideoOutCallbacks(GpuMode::Base, imports) && registerInspections == 1u && unregisterInspections == 0u && closeInspections == 0u);
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::RegisterInspection, {PassiveImportFailure::BuildMismatch, NativePassiveImportFailure::None}));
    allowRegisterInspection = true;
    assert(!prepareNativePassiveVideoOutCallbacks(GpuMode::Base, imports) && registerInspections == 2u && unregisterInspections == 1u && closeInspections == 0u);
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::UnregisterInspection, {PassiveImportFailure::ThunkMismatch, NativePassiveImportFailure::None}));
    allowUnregisterInspection = true;
    assert(!prepareNativePassiveVideoOutCallbacks(GpuMode::Base, imports) && registerInspections == 3u && unregisterInspections == 2u && closeInspections == 1u);
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::CloseInspection, {PassiveImportFailure::TargetOffsetMismatch, NativePassiveImportFailure::None}));
    allowCloseInspection = true;
    mismatchProcess = true;
    assert(!prepareNativePassiveVideoOutCallbacks(GpuMode::Base, imports) && registerInspections == 4u && unregisterInspections == 3u && closeInspections == 2u);
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::RegisterUnregisterMismatch));
    mismatchProcess = false;
    auto sharedTracker = std::make_shared<VideoOutRegistrationTracker>();
    std::weak_ptr<VideoOutRegistrationTracker> retainedTracker = sharedTracker;
    assert(prepareNativePassiveVideoOutCallbacks(GpuMode::Base, sharedTracker, imports) && registerInspections == 5u && unregisterInspections == 4u && closeInspections == 3u);
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::Prepared));
    assert(imports.registration.originalTarget == reinterpret_cast<std::uint64_t>(&originalRegister));
    assert(imports.unregistration.originalTarget == reinterpret_cast<std::uint64_t>(&originalUnregister));
    assert(imports.closure.originalTarget == reinterpret_cast<std::uint64_t>(&originalClose));
    assert(!prepareNativePassiveVideoOutCallbacks(GpuMode::Neo, imports) && registerInspections == 5u);
    assert(winshipping_ps4_videoout_prep_diagnostic.load(std::memory_order_acquire) == encodeNativeVideoOutPreparationDiagnostic(NativeVideoOutPreparationStage::Busy));
    assert(!prepareNativePassiveVideoOutCallbacks(GpuMode::Base, std::make_shared<VideoOutRegistrationTracker>(), imports) && registerInspections == 5u);

    assert(registerBuffers(fixture) == 3 && fixture.registerCalls == 1u && fixture.copyCalls >= 6u && fixture.protectionCalls > 0u);
    assert(firstVideoOutRegisterEvent.snapshot(firstRegister) && firstRegister.kind == NativeFirstDisplayEventKind::VideoOutRegister && firstRegister.order != 0u && firstRegister.handle == 7 && firstRegister.index == 0 && firstRegister.count == 2 && firstRegister.result == 3 && firstRegister.surfaceTracked);
    std::uint32_t logged = 0u;
    drainNativeFirstDisplayEvents([&](const NativeFirstDisplayEvent& event) { assert(event.order == firstRegister.order); ++logged; });
    drainNativeFirstDisplayEvents([&](const NativeFirstDisplayEvent&) { ++logged; });
    assert(logged == 1u);
    assert(tryNativePassiveVideoOutDiagnosticSnapshot(7, 1, surface) && surface.address == Fixture::SecondSurface && surface.registrationGroup == 3 && surface.gpuMode == GpuMode::Base);
    {
        auto submission = sharedTracker->tryLockSubmission();
        assert(submission.owns_lock() && sharedTracker->beginModifiedSubmit(submission) && !sharedTracker->mutationAllowed(submission));
        const std::uint32_t previousGeneration = surface.generation;
        assert(registerBuffers(fixture) == -1 && unregisterBuffers(fixture) == -1 && closeOutput(fixture) == -1);
        assert(fixture.registerCalls == 1u && fixture.unregisterCalls == 0u && fixture.closeCalls == 0u);
        assert(tryNativePassiveVideoOutDiagnosticSnapshot(7, 1, surface) && surface.generation == previousGeneration);
        sharedTracker->endModifiedSubmit(submission);
        assert(sharedTracker->mutationAllowed(submission));
    }
    fixture.expectInvalidatedDuringOriginal = true;
    assert(registerBuffers(fixture) == 3 && fixture.registerCalls == 2u);
    assert(tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.unregisterResult = -7;
    assert(unregisterBuffers(fixture) == -7 && fixture.unregisterCalls == 1u && !tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));

    fixture.expectInvalidatedDuringOriginal = false;
    assert(registerBuffers(fixture) == 3 && fixture.registerCalls == 3u && tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.denyCopy = true;
    fixture.expectInvalidatedDuringOriginal = true;
    assert(registerBuffers(fixture) == 3 && fixture.registerCalls == 4u && !tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.denyCopy = false;
    fixture.registerResult = -9;
    assert(registerBuffers(fixture) == -9 && fixture.registerCalls == 5u && !tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.expectInvalidatedDuringOriginal = false;
    fixture.registerResult = 3;
    assert(registerBuffers(fixture) == 3 && tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.expectInvalidatedDuringOriginal = true;
    fixture.closeResult = -4;
    assert(closeOutput(fixture) == -4 && fixture.closeCalls == 1u && !tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.expectInvalidatedDuringOriginal = false;
    assert(registerBuffers(fixture) == 3 && tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.expectInvalidatedDuringOriginal = true;
    fixture.closeResult = 0;
    assert(closeOutput(fixture) == 0 && fixture.closeCalls == 2u && !tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.expectInvalidatedDuringOriginal = false;
    fixture.closeDuringRegister = true;
    assert(registerBuffers(fixture) == 3 && fixture.closeCalls == 3u && !tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    fixture.closeDuringRegister = false;
    fixture.registerDuringRegister = true;
    assert(registerBuffers(fixture) == 3 && fixture.nestedPublishedGeneration != 0u && tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface) && surface.generation == fixture.nestedPublishedGeneration);

    std::promise<void> enteredPromise;
    std::promise<void> releasePromise;
    auto entered = enteredPromise.get_future();
    auto release = releasePromise.get_future();
    std::thread submitting([&]() {
        auto lease = sharedTracker->tryLockSubmission();
        assert(lease.owns_lock() && sharedTracker->beginModifiedSubmit(lease));
        enteredPromise.set_value();
        release.wait();
        sharedTracker->endModifiedSubmit(lease);
    });
    entered.wait();
    assert(!sharedTracker->tryLockSubmission().owns_lock());
    std::promise<std::array<std::int32_t, 3>> mutationPromise;
    auto mutationResults = mutationPromise.get_future();
    std::thread mutating([&]() { mutationPromise.set_value({registerBuffers(fixture), unregisterBuffers(fixture), closeOutput(fixture)}); });
    assert(mutationResults.wait_for(std::chrono::seconds(1)) == std::future_status::ready);
    assert((mutationResults.get() == std::array<std::int32_t, 3>{-1, -1, -1}));
    mutating.join();
    assert(tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    releasePromise.set_value();
    submitting.join();
    assert(closeOutput(fixture) == 0 && !tryNativePassiveVideoOutDiagnosticSnapshot(7, 0, surface));
    sharedTracker.reset();
    assert(!retainedTracker.expired());
    return 0;
}
