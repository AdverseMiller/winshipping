#include "platform/ps4/game/NativeOneShotActivation.hpp"
#include "platform/ps4/display/ingame/ProcessLifetimeImportPin.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

using namespace Winshipping::Ps4::Ingame;
using namespace Winshipping::Ps4::Game;

namespace {

struct Fixture {
    std::array<std::uint64_t, 4> slots{{0x700008u, 0x700010u, 0x700018u, 0x800020u}};
    std::array<GnmDirectMemoryType, 30> allocationTypes{};
    std::array<std::size_t, 30> allocationBytes{};
    std::uint32_t allocations{};
    std::uint32_t unmaps{};
    std::uint32_t installs{};
    std::uint32_t failInstallAt{};
    bool failVideoOut{};
    bool failGnm{};
    bool failGnmAfterPin{};
    bool loseFrameAfterPin{};
    bool failAllocation{};
    std::uint32_t failAllocationAt{30u};
    bool sawOneShotMode{};
    bool sawFrame{};
    GnmDescriptorPolicy expectedDescriptorPolicy{GnmDescriptorPolicy::Conservative};
    std::uint32_t expectedBurstCount{1u};
    bool expectedProduction{};

    static std::int32_t allocate(void* raw, std::size_t bytes, std::size_t alignment, GnmDirectMemoryType type, std::uint64_t& offset) {
        auto& self = *static_cast<Fixture*>(raw);
        if (self.failAllocation || self.allocations >= self.failAllocationAt || self.allocations >= self.allocationTypes.size()) return -1;
        assert(alignment == GnmMemoryPageBytes);
        self.allocationTypes[self.allocations] = type;
        self.allocationBytes[self.allocations] = bytes;
        offset = static_cast<std::uint64_t>(++self.allocations) * GnmMemoryPageBytes;
        return 0;
    }

    static std::int32_t map(void*, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t, std::size_t alignment) {
        assert(protection == GnmCpuGpuReadWrite && alignment == GnmMemoryPageBytes);
        void* pointer{};
        if (posix_memalign(&pointer, alignment, bytes) != 0) return -1;
        *output = pointer;
        return 0;
    }

    static bool mapping(void*, void* pointer, std::size_t bytes, std::uint32_t protection) { return pointer && bytes && protection == GnmCpuGpuReadWrite; }
    static std::int32_t unmap(void* raw, void* pointer, std::size_t) { ++static_cast<Fixture*>(raw)->unmaps; std::free(pointer); return 0; }
    static std::int32_t release(void*, std::uint64_t, std::size_t) { return 0; }
    static bool publishMapping(void*, const GnmMemoryView& view) { return view.cpuAddress && view.usableBytes >= view.requestedBytes; }
    static void flush(void*) {}
    static bool sameProcess(void*, const PassiveImportSnapshot&) { return true; }

    static std::size_t index(std::uint64_t slot) { return static_cast<std::size_t>((slot - 0x200008u) / 8u); }
    static OneShotRelroResult install(void* raw, const PassiveImportSnapshot& target) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.installs;
        if (self.installs == self.failInstallAt) return {OneShotRelroError::PermissionDenied, false, false};
        self.slots[index(target.slot)] = target.callbackAddress;
        return {OneShotRelroError::None, true, false};
    }

    static bool installed(void* raw, const PassiveImportSnapshot& target) noexcept { return static_cast<Fixture*>(raw)->slots[index(target.slot)] == target.callbackAddress; }
    NativeOneShotActivationOps ops() { return {{this, nullptr, allocate, map, mapping, unmap, release}, {this, publishMapping, flush}, {this, sameProcess, install, installed}, {this, [](void*, std::uint64_t& queue) { queue = 1u; return true; }, [](void*, std::uint64_t, std::uint32_t) { return true; }, [](void*, std::uint64_t, std::uint32_t) {}, [](void*, std::uint64_t) {}, [](void*, std::uint64_t, NativeFlipEventRecord&) { return NativeFlipEventSample::None; }, [](void*, std::uint32_t, NativeFlipStatus& status) { status = {1u, 1, 1, 0, 0}; return true; }}}; }
};

Fixture* current{};
bool presenterFirstUse{true};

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
    output.library = module(gnm ? 3u : 2u, gnm ? "libSceGnmDriverForNeoMode.sprx" : "libSceVideoOut.sprx", gnm ? 0x800000u : 0x700000u);
    output.callbackModule = module(4u, "winshipping.prx", 0x900000u);
    output.thunkRegion = {0x110000u, 0x130000u, 5u};
    output.slotRegion = {0x200000u, 0x204000u, 1u};
    output.targetRegion = {gnm ? 0x800000u : 0x700000u, gnm ? 0x804000u : 0x704000u, 5u};
    output.callbackRegion = {0x900000u, 0x904000u, 5u};
    return output;
}

std::vector<std::uint8_t> frame(bool production = false) {
    WinshippingPs4RasterHeader header{};
    header.sequence = 7u;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = production ? 1920u : 16u;
    header.viewportHeight = production ? 1080u : 16u;
    header.contentWidth = 1u;
    header.contentHeight = 1u;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = 4u;
    header.pixelBytes = 4u;
    header.totalBytes = sizeof(header) + 4u;
    std::vector<std::uint8_t> bytes(header.totalBytes, 0xffu);
    std::memcpy(bytes.data(), &header, sizeof(header));
    return bytes;
}

}

namespace Winshipping::Ps4::Ingame {

bool pollNativeProductionGnmCompletion() { return false; }

GnmFramePresenter::GnmFramePresenter(const FrameMailbox& mailbox, std::uint32_t slotCount, std::uint32_t generation) : mailbox_(mailbox), slots_(slotCount, generation) {}
bool GnmFramePresenter::firstUseEligible() const { return presenterFirstUse; }

bool prepareNativePassiveVideoOutCallbacks(GpuMode mode, std::shared_ptr<VideoOutRegistrationTracker> registrations, NativePassiveVideoOutImports& output) {
    assert(current && registrations && (mode == GpuMode::Base || mode == GpuMode::Neo));
    if (current->failVideoOut) return false;
    output = {snapshot(0x200008u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_register), false), snapshot(0x200010u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_unregister), false), snapshot(0x200018u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_close), false)};
    return true;
}

bool prepareNativeIntegratedGnmCallback(const NativeIntegratedGnmSetup& setup, PassiveImportSnapshot& output) {
    assert(current && setup.mailbox && setup.registrations && setup.presenter && setup.owner);
    current->sawOneShotMode = setup.mode == (current->expectedProduction ? NativeIntegratedGnmMode::ProductionRing : current->expectedBurstCount == 1u ? NativeIntegratedGnmMode::ExistingGameTerminalOnce : NativeIntegratedGnmMode::ExistingGameTerminalBurst) && setup.burstFrames.size() + 1u == current->expectedBurstCount && setup.descriptorPolicy == current->expectedDescriptorPolicy && !setup.completedGpuSerial && !setup.completedGpuSerialVerified && !setup.terminalFence && !setup.owner->processLifetimePinned() && setup.owner->firstUseEligible();
    for (const auto& pair : setup.burstFrames) current->sawOneShotMode = current->sawOneShotMode && pair.owner && pair.presenter && pair.owner.get() != setup.owner.get() && pair.presenter.get() != setup.presenter.get() && pair.owner->ready() && pair.owner->firstUseEligible() && !pair.owner->processLifetimePinned();
    FrameSnapshot frame{};
    current->sawFrame = setup.mailbox->trySnapshot(frame) && frame.active && frame.frame && !frame.frame->empty();
    assert(current->sawOneShotMode && current->sawFrame && setup.owner->ready());
    if (current->failGnm) return false;
    assert(setup.owner->pinProcessLifetime());
    for (const auto& pair : setup.burstFrames) assert(pair.owner->pinProcessLifetime());
    if (current->failGnmAfterPin) return false;
    if (current->loseFrameAfterPin) setup.mailbox->close();
    output = snapshot(0x200020u, reinterpret_cast<std::uint64_t>(&winshipping_ps4_integrated_gnm_submit), true);
    return true;
}

}

extern "C" std::int32_t winshipping_ps4_passive_videoout_register(std::int32_t, std::int32_t, void* const*, std::int32_t, const OrbisVideoOutBufferAttribute*) { return -1; }
extern "C" std::int32_t winshipping_ps4_passive_videoout_unregister(std::int32_t, int) { return -1; }
extern "C" std::int32_t winshipping_ps4_passive_videoout_close(std::int32_t) { return -1; }
extern "C" std::int32_t winshipping_ps4_integrated_gnm_submit(std::uint32_t, void*[], std::uint32_t*, void*[], std::uint32_t*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint64_t) { return -1; }

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string_view mode = argv[1];
    Fixture fixture;
    current = &fixture;
    std::array<std::uint32_t, 64> shaderWords{};
    auto mailbox = std::make_shared<FrameMailbox>();
    const bool production = mode == "production-success";
    assert(mailbox->open(production ? OverlayViewport{1920u, 1080u} : OverlayViewport{16u, 16u}));
    auto presenter = std::make_shared<GnmFramePresenter>(*mailbox, 1u, 1u);
    NativeOneShotActivationRequest request{{mailbox, presenter}, GpuMode::Base, {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 1u, 1u}, 0u};
    if (mode == "success" || mode == "burst-success" || mode == "burst-allocation-failure" || production) { request.verifiedGpuMode = GpuMode::Neo; request.descriptorPolicy = GnmDescriptorPolicy::ObservedNeoTarget; fixture.expectedDescriptorPolicy = request.descriptorPolicy; }
    if (production) { request.mode = NativeOneShotActivationMode::ProductionRing; request.productionRingSlots = 6u; fixture.expectedBurstCount = 6u; fixture.expectedProduction = true; }
    if (mode == "burst-success" || mode == "burst-allocation-failure" || mode == "burst-default-rejected") { request.burstFrameCount = 3u; fixture.expectedBurstCount = 3u; }
    if (mode == "burst-success" || mode == "burst-allocation-failure") request.burstDelaySeconds = 45u;
    if (mode == "burst-invalid-count") request.burstFrameCount = 181u;
    if (mode == "burst-allocation-failure") fixture.failAllocationAt = 6u;
    if (mode != "missing-frame") {
        const auto bytes = frame(production);
        assert(mailbox->publish(bytes.data(), bytes.size()));
    }
    auto otherMailbox = std::make_shared<FrameMailbox>();
    if (mode == "invalid-ownership") request.ownership.presenter = std::make_shared<GnmFramePresenter>(*otherMailbox, 1u, 1u);
    if (mode == "invalid-mode") request.verifiedGpuMode = GpuMode::Unknown;
    if (mode == "observed-base-rejected") request.descriptorPolicy = GnmDescriptorPolicy::ObservedNeoTarget;
    if (mode == "used-presenter") presenterFirstUse = false;
    if (mode == "allocation-failure") fixture.failAllocation = true;
    if (mode == "videoout-failure") fixture.failVideoOut = true;
    if (mode == "gnm-failure") fixture.failGnm = true;
    if (mode == "gnm-failure-after-pin") fixture.failGnmAfterPin = true;
    if (mode == "frame-changed") fixture.loseFrameAfterPin = true;
    if (mode == "partial-install") fixture.failInstallAt = 2u;
    const NativeOneShotActivationReport report = activateNativeIngameOneShot(request, fixture.ops());
    const NativeOneShotActivationReport saved = snapshotNativeIngameOneShotActivation();
    assert(saved.error == report.error && saved.ownerPinned == report.ownerPinned && saved.imports.attemptedSlots == report.imports.attemptedSlots);
    assert(activateNativeIngameOneShot(request, fixture.ops()).error == NativeOneShotActivationError::AlreadyAttempted);
    if (mode == "missing-frame") assert(report.error == NativeOneShotActivationError::MissingStagedFrame && fixture.allocations == 0u && fixture.installs == 0u);
    else if (mode == "invalid-ownership") assert(report.error == NativeOneShotActivationError::InvalidOwnership && fixture.allocations == 0u);
    else if (mode == "invalid-mode" || mode == "observed-base-rejected" || mode == "used-presenter" || mode == "burst-default-rejected" || mode == "burst-invalid-count") assert(report.error == NativeOneShotActivationError::InvalidRequest && fixture.allocations == 0u);
    else if (mode == "allocation-failure") assert(report.error == NativeOneShotActivationError::ResourceAcquireFailed && report.resourceError == GnmMemoryError::AllocationFailed && fixture.allocations == 0u);
    else if (mode == "burst-allocation-failure") assert(report.error == NativeOneShotActivationError::ResourceAcquireFailed && report.resourceError == GnmMemoryError::AllocationFailed && fixture.allocations == 6u && fixture.unmaps == 6u && fixture.installs == 0u && !report.ownerPinned);
    else if (mode == "videoout-failure") assert(report.error == NativeOneShotActivationError::VideoOutPreparationFailed && fixture.allocations == 5u && fixture.unmaps == 5u && !report.ownerPinned && !processLifetimeImportCallbacksPinned());
    else if (mode == "gnm-failure") assert(report.error == NativeOneShotActivationError::GnmPreparationFailed && fixture.allocations == 5u && fixture.unmaps == 5u && !report.ownerPinned && !processLifetimeImportCallbacksPinned());
    else if (mode == "gnm-failure-after-pin") assert(report.error == NativeOneShotActivationError::GnmPreparationFailed && fixture.allocations == 5u && !fixture.unmaps && report.ownerPinned && !processLifetimeImportCallbacksPinned());
    else if (mode == "frame-changed") assert(report.error == NativeOneShotActivationError::StagedFrameChanged && fixture.allocations == 5u && !fixture.unmaps && !fixture.installs && report.ownerPinned && !processLifetimeImportCallbacksPinned());
    else if (mode == "partial-install") assert(report.error == NativeOneShotActivationError::ImportInstallationFailed && report.imports.error == IngameImportInstallError::VideoOutInstallFailed && report.imports.attemptedSlots == 2u && fixture.installs == 2u && report.ownerPinned && processLifetimeImportCallbacksPinned());
    else if (mode == "success" || mode == "burst-success" || production) assert(report && report.gnmPrepared && report.imports.compositorInstalled && report.imports.attemptedSlots == 4u && fixture.installs == 4u && report.ownerPinned && processLifetimeImportCallbacksPinned() && fixture.allocations == (production ? 30u : mode == "burst-success" ? 15u : 5u));
    else assert(false);
    if (fixture.allocations == 5u || fixture.allocations == 15u || production) {
        for (std::size_t first = 0u; first < fixture.allocations; first += 5u) {
            assert(fixture.allocationTypes[first] == GnmDirectMemoryType::Garlic && fixture.allocationTypes[first + 1u] == GnmDirectMemoryType::Garlic && fixture.allocationTypes[first + 2u] == GnmDirectMemoryType::Garlic && fixture.allocationTypes[first + 3u] == GnmDirectMemoryType::Onion && fixture.allocationTypes[first + 4u] == GnmDirectMemoryType::Garlic);
            for (std::size_t index = 0u; index < 5u; ++index) assert(fixture.allocationBytes[first + index] == (production && index == 0u ? 8306688u : GnmMemoryPageBytes));
        }
        if (production) { std::size_t bytes{}; for (std::size_t index = 0u; index < fixture.allocations; ++index) bytes += fixture.allocationBytes[index]; assert(bytes == 50233344u && bytes < 64u * 1024u * 1024u); }
    }
    return 0;
}
