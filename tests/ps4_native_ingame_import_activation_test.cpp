#include "platform/ps4/display/ingame/NativeIngameImportActivation.hpp"
#include "platform/ps4/display/ingame/ProcessLifetimeImportPin.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string_view>
#include <thread>

using namespace Winshipping::Ps4::Ingame;

namespace {
bool zeroExecutableHandle{};
const char* videoOutLibraryName{"libSceVideoOut.sprx"};
const char* gnmLibraryName{"libSceGnmDriverForNeoMode.sprx"};

ImportModule module(std::uint32_t handle, const char* name, std::uint64_t begin) {
    ImportModule output{};
    output.handle = handle;
    std::memcpy(output.name.data(), name, std::strlen(name) + 1u);
    output.segmentCount = 1u;
    output.segments[0] = {begin, begin + 0x4000u, 5u};
    output.fingerprint[0] = static_cast<std::uint8_t>(handle);
    return output;
}

PassiveImportSnapshot snapshot(std::uint64_t slot, std::uint64_t callback, bool gnm) {
    PassiveImportSnapshot output{};
    output.pid = 72;
    output.imageBase = 0x100000u;
    output.thunk = 0x110000u + slot;
    output.slot = slot;
    output.originalTarget = (gnm ? 0x800000u : 0x700000u) + (slot & 0xFFFu);
    output.callbackAddress = callback;
    output.executable = module(1u, "eboot.bin", 0x100000u);
    if (zeroExecutableHandle) output.executable.handle = 0u;
    output.library = module(gnm ? 3u : 2u, gnm ? gnmLibraryName : videoOutLibraryName, gnm ? 0x800000u : 0x700000u);
    output.callbackModule = module(4u, "winshipping.prx", 0x900000u);
    output.thunkRegion = {0x110000u, 0x130000u, 5u};
    output.slotRegion = {0x200000u, 0x204000u, 1u};
    output.targetRegion = {gnm ? 0x800000u : 0x700000u, gnm ? 0x804000u : 0x704000u, 5u};
    output.callbackRegion = {0x900000u, 0x904000u, 5u};
    return output;
}

NativePassiveVideoOutImports videoOut() { return {snapshot(0x200008u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_register), false), snapshot(0x200010u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_unregister), false), snapshot(0x200018u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_close), false)}; }
bool invalidPassive{};
bool wrongPassiveCallback{};

struct Fixture {
    std::array<std::uint64_t, 4> slots{{0x700008u, 0x700010u, 0x700018u, 0x800020u}};
    NativeVideoOutInstallationGate gate{};
    std::uint32_t calls{};
    std::uint32_t failAt{};
    std::uint32_t driftAt{};
    bool processCurrent{true};

    static std::size_t index(std::uint64_t slot) { return static_cast<std::size_t>((slot - 0x200008u) / 8u); }
    static bool sameProcess(void* context, const PassiveImportSnapshot&) { return static_cast<Fixture*>(context)->processCurrent; }
    static OneShotRelroResult install(void* context, const PassiveImportSnapshot& target) {
        auto& self = *static_cast<Fixture*>(context);
        const std::uint32_t attempt = ++self.calls;
        if (self.failAt == attempt) return {OneShotRelroError::PermissionDenied, false, false};
        self.slots[index(target.slot)] = target.callbackAddress;
        if (self.driftAt == attempt) self.slots[index(target.slot)] = 0xdeadbeefu;
        if (self.gate.context) assert(!self.gate.ready(self.gate.context.get()) && !self.gate.allSlotsInstalled(self.gate.context.get()));
        return {OneShotRelroError::None, true, false};
    }
    static bool installed(void* context, const PassiveImportSnapshot& target) noexcept {
        auto& self = *static_cast<Fixture*>(context);
        return self.slots[index(target.slot)] == target.callbackAddress;
    }
    IngameImportInstallOps ops() { return {this, sameProcess, install, installed}; }
};

}

namespace Winshipping::Ps4::Ingame {

bool prepareNativePassiveVideoOutCallbacks(GpuMode verifiedGpuMode, std::shared_ptr<VideoOutRegistrationTracker> tracker, NativePassiveVideoOutImports& output) {
    assert((verifiedGpuMode == GpuMode::Base || verifiedGpuMode == GpuMode::Neo) && tracker);
    output = ::videoOut();
    if (::invalidPassive) output.closure.slot = output.registration.slot;
    if (::wrongPassiveCallback) output.closure.callbackAddress = 0x900300u;
    return true;
}

bool prepareNativeIntegratedGnmCallback(const NativeIntegratedGnmSetup& setup, PassiveImportSnapshot& output) {
    assert(setup.registrations && setup.videoOutGate.context && setup.videoOutGate.allSlotsInstalled && !setup.videoOutGate.allSlotsInstalled(setup.videoOutGate.context.get()));
    output = ::snapshot(0x200020u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_integrated_gnm_submit), true);
    return true;
}

}

extern "C" std::int32_t winshipping_ps4_passive_videoout_register(std::int32_t, std::int32_t, void* const*, std::int32_t, const OrbisVideoOutBufferAttribute*) { return -1; }
extern "C" std::int32_t winshipping_ps4_passive_videoout_unregister(std::int32_t, int) { return -1; }
extern "C" std::int32_t winshipping_ps4_passive_videoout_close(std::int32_t) { return -1; }
extern "C" std::int32_t winshipping_ps4_integrated_gnm_submit(std::uint32_t, void*[], std::uint32_t*, void*[], std::uint32_t*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint64_t) { return -1; }

int main(int argc, char** argv) {
    assert(!processLifetimeImportCallbacksPinned());
    Fixture fixture;
    const std::string_view mode = argc == 2 ? argv[1] : "success";
    auto tracker = std::make_shared<VideoOutRegistrationTracker>();
    NativePassiveVideoOutImports inspected{};
    assert(!NativeIngameImportActivation::create(GpuMode::Unknown, tracker, fixture.ops(), inspected) && !processLifetimeImportCallbacksPinned());
    invalidPassive = true;
    assert(!NativeIngameImportActivation::create(GpuMode::Base, tracker, fixture.ops(), inspected) && !processLifetimeImportCallbacksPinned());
    invalidPassive = false;
    wrongPassiveCallback = true;
    assert(!NativeIngameImportActivation::create(GpuMode::Base, tracker, fixture.ops(), inspected) && !processLifetimeImportCallbacksPinned());
    wrongPassiveCallback = false;
    videoOutLibraryName = "libSceVideoOut.prx";
    auto aliasCoordinator = NativeIngameImportActivation::create(GpuMode::Base, tracker, fixture.ops(), inspected);
    assert(aliasCoordinator && !processLifetimeImportCallbacksPinned());
    gnmLibraryName = "libSceGnmDriver.prx";
    NativeIntegratedGnmSetup aliasSetup{};
    aliasSetup.registrations = tracker;
    PassiveImportSnapshot aliasGnm{};
    assert(aliasCoordinator->prepareAndBindGnm(aliasSetup, aliasGnm) && aliasGnm.library.handle == 3u);
    videoOutLibraryName = "libSceVideoOut.prx.extra";
    assert(!NativeIngameImportActivation::create(GpuMode::Base, tracker, fixture.ops(), inspected));
    videoOutLibraryName = "libSceVideoOut.sprx";
    auto rejectedGnm = NativeIngameImportActivation::create(GpuMode::Base, tracker, fixture.ops(), inspected);
    assert(rejectedGnm);
    gnmLibraryName = "libSceGnmDriver.prx.extra";
    PassiveImportSnapshot refusedAlias{};
    assert(!rejectedGnm->prepareAndBindGnm(aliasSetup, refusedAlias) && !refusedAlias.slot);
    gnmLibraryName = "libSceGnmDriverForNeoMode.sprx";
    zeroExecutableHandle = true;
    auto coordinator = NativeIngameImportActivation::create(GpuMode::Base, tracker, fixture.ops(), inspected);
    assert(coordinator);
    assert(inspected.registration.executable.handle == 0u && inspected.unregistration.executable.handle == 0u && inspected.closure.executable.handle == 0u);
    auto gate = coordinator->videoOutGate();
    assert(gate.context && gate.allSlotsInstalled && gate.ready && gate.sequence && gate.sequence(gate.context.get()) == 2u && !gate.ready(gate.context.get()) && !gate.allSlotsInstalled(gate.context.get()));
    fixture.gate = gate;
    NativeIntegratedGnmSetup wrongSetup{};
    wrongSetup.registrations = std::make_shared<VideoOutRegistrationTracker>();
    PassiveImportSnapshot refused{};
    assert(!coordinator->prepareAndBindGnm(wrongSetup, refused) && !refused.slot);
    NativeIntegratedGnmSetup setup{};
    setup.registrations = tracker;
    PassiveImportSnapshot gnm{};
    assert(coordinator->prepareAndBindGnm(setup, gnm) && gnm.slot == 0x200020u && !processLifetimeImportCallbacksPinned());
    const std::uint64_t boundSequence = gate.sequence(gate.context.get());
    assert(boundSequence > 2u && !(boundSequence & 1u));
    PassiveImportSnapshot duplicate{};
    assert(!coordinator->prepareAndBindGnm(setup, duplicate) && !duplicate.slot);
    if (mode == "unload-race") {
        std::atomic<bool> start{false};
        bool unloadApproved{};
        IngameImportInstallReport raced{};
        std::thread unloading([&] { while (!start.load(std::memory_order_acquire)) {} unloadApproved = approveProcessLifetimeImportUnload(); });
        std::thread installing([&] { while (!start.load(std::memory_order_acquire)) {} raced = coordinator->installOnce(); });
        start.store(true, std::memory_order_release);
        unloading.join();
        installing.join();
        if (unloadApproved) assert(raced.error == IngameImportInstallError::UnloadApproved && !fixture.calls && !processLifetimeImportCallbacksPinned());
        else assert(raced && fixture.calls == 4u && processLifetimeImportCallbacksPinned());
        return 0;
    }
    if (mode == "unload-first") {
        assert(approveProcessLifetimeImportUnload() && !processLifetimeImportCallbacksPinned());
        const IngameImportInstallReport refusedInstall = coordinator->installOnce();
        assert(refusedInstall.error == IngameImportInstallError::UnloadApproved && !refusedInstall.attemptedSlots && !fixture.calls && !coordinator->compositorInstalled());
        return 0;
    }
    if (mode == "process-drift") {
        fixture.processCurrent = false;
        const IngameImportInstallReport refusedInstall = coordinator->installOnce();
        assert(refusedInstall.error == IngameImportInstallError::ProcessChanged && !refusedInstall.attemptedSlots && !fixture.calls && !processLifetimeImportCallbacksPinned());
        fixture.processCurrent = true;
    }
    if (mode == "observer-failure") fixture.failAt = 2u;
    if (mode == "observer-drift") fixture.driftAt = 3u;
    if (mode == "gnm-failure") fixture.failAt = 4u;
    const IngameImportInstallReport result = coordinator->installOnce();
    assert(gate.sequence(gate.context.get()) > boundSequence && !(gate.sequence(gate.context.get()) & 1u));
    assert(processLifetimeImportCallbacksPinned() && result.callbackMayBeReferenced && result.pageMayBeWritable == (mode == "observer-drift"));
    assert(!approveProcessLifetimeImportUnload());
    assert(coordinator->installOnce().error == IngameImportInstallError::AlreadyAttempted);
    if (mode == "success") {
        assert(result && result.attemptedSlots == 4u && result.compositorInstalled && fixture.calls == 4u && coordinator->compositorInstalled() && gate.ready(gate.context.get()) && gate.allSlotsInstalled(gate.context.get()));
        fixture.slots[0] = 0xdeadbeefu;
        assert(!coordinator->videoOutSlotsInstalled() && !coordinator->compositorInstalled() && !gate.allSlotsInstalled(gate.context.get()));
    } else if (mode == "observer-failure") {
        assert(result.error == IngameImportInstallError::VideoOutInstallFailed && result.attemptedSlots == 2u && fixture.calls == 2u && !coordinator->compositorInstalled() && !gate.allSlotsInstalled(gate.context.get()));
    } else if (mode == "observer-drift") {
        assert(result.error == IngameImportInstallError::VideoOutVerificationFailed && result.attemptedSlots == 3u && fixture.calls == 3u && !coordinator->compositorInstalled() && !gate.allSlotsInstalled(gate.context.get()));
    } else if (mode == "gnm-failure") {
        assert(result.error == IngameImportInstallError::GnmInstallFailed && result.attemptedSlots == 4u && fixture.calls == 4u && !coordinator->compositorInstalled() && !gate.allSlotsInstalled(gate.context.get()));
    } else if (mode == "process-drift") {
        assert(result && result.attemptedSlots == 4u && fixture.calls == 4u && coordinator->compositorInstalled() && gate.allSlotsInstalled(gate.context.get()));
    } else assert(false);
    return 0;
}
