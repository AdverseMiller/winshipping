#include "platform/ps4/display/ingame/NativeIntegratedGnmCallback.hpp"
#include "platform/ps4/display/ingame/NativeFirstDisplayEvents.hpp"
#include "platform/ps4/display/ingame/NativeGnmSubmitTrace.hpp"
#include "platform/ps4/display/ingame/NativeGnmBurstTrace.hpp"
#include "platform/ps4/display/ingame/NativeGnmSubmitReads.hpp"
#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace {

using namespace Winshipping::Ps4::Ingame;

struct Pool {
    std::array<void*, 32> mapped{};
    std::uint32_t allocated{};
    std::uint32_t flushed{};
    std::atomic<bool>* gateToClearOnFlush{};
    std::atomic<std::uint64_t>* clockToAdvanceOnFlush{};
    std::uint64_t clockAdvanceValue{};

    ~Pool() { for (void* pointer : mapped) std::free(pointer); }

    static std::int32_t allocate(void* opaque, std::size_t, std::size_t alignment, GnmDirectMemoryType, std::uint64_t& offset) {
        auto& pool = *static_cast<Pool*>(opaque);
        if (alignment != GnmMemoryPageBytes || pool.allocated >= pool.mapped.size()) return -1;
        offset = 0x100000u + static_cast<std::uint64_t>(pool.allocated++) * 0x1000000u;
        return 0;
    }

    static std::int32_t map(void* opaque, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
        auto& pool = *static_cast<Pool*>(opaque);
        if (!output || protection != GnmCpuGpuReadWrite || alignment != GnmMemoryPageBytes || offset < 0x100000u || (offset - 0x100000u) % 0x1000000u) return -1;
        const auto index = static_cast<std::size_t>((offset - 0x100000u) / 0x1000000u);
        if (index >= pool.mapped.size() || pool.mapped[index]) return -1;
        pool.mapped[index] = std::aligned_alloc(GnmMemoryPageBytes, bytes);
        *output = pool.mapped[index];
        return *output ? 0 : -1;
    }

    static bool verify(void* opaque, void* pointer, std::size_t bytes, std::uint32_t protection) {
        auto& pool = *static_cast<Pool*>(opaque);
        if (!pointer || !bytes || protection != GnmCpuGpuReadWrite) return false;
        for (void* candidate : pool.mapped) {
            if (pointer == candidate) return true;
        }
        return false;
    }

    static std::int32_t unmap(void* opaque, void* pointer, std::size_t) {
        auto& pool = *static_cast<Pool*>(opaque);
        for (void*& candidate : pool.mapped) {
            if (candidate != pointer) continue;
            std::free(candidate);
            candidate = nullptr;
            return 0;
        }
        return -1;
    }

    static std::int32_t release(void*, std::uint64_t, std::size_t) { return 0; }
    static bool verifyPublish(void* opaque, const GnmMemoryView& view) { return verify(opaque, view.cpuAddress, view.usableBytes, GnmCpuGpuReadWrite); }
    static void flush(void* opaque) {
        auto& pool = *static_cast<Pool*>(opaque);
        ++pool.flushed;
        if (pool.gateToClearOnFlush) pool.gateToClearOnFlush->store(false, std::memory_order_release);
        if (pool.clockToAdvanceOnFlush) pool.clockToAdvanceOnFlush->store(pool.clockAdvanceValue, std::memory_order_release);
    }

    GnmMemoryOps memoryOps() { return {this, nullptr, allocate, map, verify, unmap, release}; }
    GnmPublishOps publishOps() { return {this, verifyPublish, flush}; }
};

struct NativeCallFixture {
    std::array<std::uint32_t, 96> lastDcb{};
    std::array<void*, 2> direct{};
    std::array<std::uint32_t, 2> directBytes{{256u, 384u}};
    std::uint32_t calls{};
    std::uint32_t rewritten{};
    std::uint32_t count{};
    std::uint64_t flipArg{};
    std::uint64_t acceptedArg{0xF000000000000042ull};
    bool reenter{};
    bool patchTerminalTail{};
    bool delayTerminalWrite{};
    bool captureSubmittedTail{};
    std::uint32_t* terminalWord{};
    std::array<std::uint32_t, 64> submittedTail{};

    NativeCallFixture() {
        lastDcb[32] = 0xC03E1000u;
        lastDcb[33] = 0x68750777u;
        direct = {{reinterpret_cast<void*>(0x100000u), lastDcb.data()}};
    }
};

NativeCallFixture* active{};
std::uint32_t inspectionCalls{};
bool failTerminalTailRead{};
std::atomic<std::uintptr_t> blockedFenceAddress{};
std::atomic<bool> fenceReadEntered{};
std::atomic<bool> releaseFenceRead{};
constexpr std::uint64_t FlipArg = 0xF000000000000042ull;

std::int32_t fakeOriginal(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg) {
    assert(active && direct && directBytes && handle == 3u && index == 1u && flipMode == 2u && flipArg == active->acceptedArg);
    assert(compute == nullptr && computeBytes == nullptr);
    ++active->calls;
    active->count = count;
    active->flipArg = flipArg;
    if (direct != active->direct.data()) {
        ++active->rewritten;
        if (active->captureSubmittedTail) {
            assert(count && direct[count - 1u] && directBytes[count - 1u] >= 64u * sizeof(std::uint32_t));
            const auto* command = static_cast<const std::uint32_t*>(direct[count - 1u]);
            std::memcpy(active->submittedTail.data(), command + directBytes[count - 1u] / sizeof(std::uint32_t) - 64u, sizeof(active->submittedTail));
        }
        if (active->patchTerminalTail) {
            assert(active->terminalWord && count && direct[count - 1u] && directBytes[count - 1u] >= 64u * sizeof(std::uint32_t));
            auto* command = static_cast<std::uint32_t*>(direct[count - 1u]);
            auto* tail = command + directBytes[count - 1u] / sizeof(std::uint32_t) - 64u;
            assert(tail[0] == 0xC03E1000u && tail[1] == 0x68750781u);
            const std::uint32_t event = 0x500u | (tail[5] & 0x3fu) | ((tail[6] & 0x3fu) << 12);
            const std::uint32_t lowAddress = tail[2] & ~3u;
            const std::uint32_t highAddress = tail[3] & 0xffffu;
            const std::uint32_t token = tail[4];
            tail[0] = 0xC0033700u;
            tail[1] = 0x500u;
            tail[2] = 0x120000u;
            tail[3] = 0u;
            tail[4] = 1u;
            tail[5] = 0xC0331000u;
            tail[6] = 0x68750776u;
            tail[58] = 0xC0044700u;
            tail[59] = event;
            tail[60] = lowAddress;
            tail[61] = 0x22000000u | highAddress;
            tail[62] = token;
            tail[63] = 0u;
            if (!active->delayTerminalWrite) __atomic_store_n(active->terminalWord, token, __ATOMIC_RELEASE);
        }
    }
    if (active->reenter && active->calls == 1u) assert(winshipping_ps4_integrated_gnm_submit(2u, active->direct.data(), active->directBytes.data(), nullptr, nullptr, 3u, 1u, 2u, flipArg) == 37);
    return 37;
}

bool protectedRead(void*, const void* source, void* destination, std::size_t bytes) { std::memcpy(destination, source, bytes); return true; }
bool readable(void*, const void* address, std::size_t bytes) {
    const std::uintptr_t blocked = blockedFenceAddress.load(std::memory_order_acquire);
    if (blocked && bytes == sizeof(std::uint64_t) && reinterpret_cast<std::uintptr_t>(address) == blocked) {
        fenceReadEntered.store(true, std::memory_order_release);
        while (!releaseFenceRead.load(std::memory_order_acquire)) std::this_thread::yield();
    }
    return true;
}
bool terminalTailReadable(void*, const void*, std::size_t) { return !failTerminalTailRead; }
bool allVideoOutSlotsInstalled(void* opaque) noexcept { return static_cast<std::atomic<bool>*>(opaque)->load(std::memory_order_acquire); }
bool quickVideoOutReady(void* opaque) noexcept { return static_cast<std::atomic<bool>*>(opaque)->load(std::memory_order_acquire); }
bool terminalReadable(void* opaque, const std::uint32_t* address, std::size_t bytes) { return bytes == sizeof(std::uint32_t) && Pool::verify(opaque, const_cast<std::uint32_t*>(address), GnmMemoryPageBytes, GnmCpuGpuReadWrite); }
bool terminalRead(void* opaque, const std::uint32_t* address, std::uint32_t& value) {
    if (!terminalReadable(opaque, address, sizeof(value))) return false;
    value = __atomic_load_n(address, __ATOMIC_ACQUIRE);
    return true;
}

std::vector<std::uint8_t> raster() {
    WinshippingPs4RasterHeader header{};
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = 1920u;
    header.viewportHeight = 1080u;
    header.contentX = 8u;
    header.contentY = 16u;
    header.contentWidth = 8u;
    header.contentHeight = 8u;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = 32u;
    header.pixelBytes = 256u;
    header.totalBytes = sizeof(header) + header.pixelBytes;
    header.sequence = 1u;
    std::vector<std::uint8_t> frame(header.totalBytes);
    std::memcpy(frame.data(), &header, sizeof(header));
    return frame;
}

VideoOutRegistrationObservation registration(bool neo = false) {
    VideoOutRegistrationObservation observation{};
    observation.handle = 3;
    observation.count = 3;
    observation.attributes = {static_cast<std::int32_t>(SdrTenBitVideoOutFormat), 0, 0, 1920u, 1080u, 1920u, {0u, 0u}};
    observation.gpuMode = neo ? GpuMode::Neo : GpuMode::Base;
    for (std::uint32_t index = 0; index < 3u; ++index) observation.buffers[index] = {0x20c0000000ull + static_cast<std::uint64_t>(index) * 0x1000000ull, 0x800000ull};
    return observation;
}

std::int32_t submit(NativeCallFixture& fixture, std::uint64_t flipArg = FlipArg) {
    active = &fixture;
    fixture.acceptedArg = flipArg;
    return winshipping_ps4_integrated_gnm_submit(2u, fixture.direct.data(), fixture.directBytes.data(), nullptr, nullptr, 3u, 1u, 2u, flipArg);
}

void existingTail(NativeCallFixture& fixture) {
    fixture.lastDcb[33] = 0x68750781u;
    fixture.lastDcb[34] = 0x12100000u;
    fixture.lastDcb[35] = 0x12u;
    fixture.lastDcb[36] = 0x9AC34211u;
    fixture.lastDcb[37] = 0x28u;
    fixture.lastDcb[38] = 0u;
}

struct FakeFlipEvents {
    NativeFlipStatus status{1u, 1, 1, 0, 0};
    std::vector<std::int64_t> events{};
    std::array<std::size_t, 64u> nextEvent{};
    std::uint64_t nextQueue{1u};
    std::atomic<std::uint64_t> blockQueue{};
    std::atomic<bool> pollEntered{};
    std::atomic<bool> releasePoll{};
    static bool create(void* opaque, std::uint64_t& queue) {
        auto& source = *static_cast<FakeFlipEvents*>(opaque);
        if (source.nextQueue >= source.nextEvent.size()) return false;
        queue = source.nextQueue++;
        return true;
    }
    static bool add(void*, std::uint64_t queue, std::uint32_t handle) { return queue > 0u && queue < 64u && handle == 3u; }
    static void remove(void*, std::uint64_t, std::uint32_t) {}
    static void close(void*, std::uint64_t) {}
    static NativeFlipEventSample poll(void* opaque, std::uint64_t queue, NativeFlipEventRecord& event) {
        auto& source = *static_cast<FakeFlipEvents*>(opaque);
        if (queue == source.blockQueue.load(std::memory_order_acquire)) {
            source.pollEntered.store(true, std::memory_order_release);
            while (!source.releasePoll.load(std::memory_order_acquire)) std::this_thread::yield();
        }
        if (!queue || queue >= source.nextEvent.size() || source.nextEvent[queue] >= source.events.size()) return NativeFlipEventSample::None;
        event.flipArg = source.events[source.nextEvent[queue]++];
        return NativeFlipEventSample::Signaled;
    }
    static bool read(void* opaque, std::uint32_t handle, NativeFlipStatus& output) {
        if (handle != 3u) return false;
        output = static_cast<FakeFlipEvents*>(opaque)->status;
        return true;
    }
    NativeFlipEventOps ops() { return {this, create, add, remove, close, poll, read}; }
};

int testProductionRing(bool ambiguous, bool changed = false, bool invalidStatus = false, bool changedAfterSubmit = false, bool sixSlots = false, bool gateDuringPrepare = false, bool slowPendingPoll = false, bool slowReadyPoll = false, bool slowFenceSample = false, bool reenterProduction = false, bool inactiveMailbox = false) {
    Pool pool;
    auto registrations = std::make_shared<VideoOutRegistrationTracker>();
    auto mailbox = std::make_shared<FrameMailbox>();
    assert(mailbox->open({1920u, 1080u}));
    const auto frame = raster();
    assert(mailbox->publish(frame.data(), frame.size()));
    assert(registrations->observeRegister(registration(true)));
    auto gateFlag = std::make_shared<std::atomic<bool>>(true);
    auto flip = std::make_shared<NativeFlipEventCompletion>();
    FakeFlipEvents events;
    std::array<std::uint32_t, 128> shaderWords{};
    shaderWords[0] = 0x8F058804u;
    NativeIntegratedGnmSetup setup{};
    setup.mailbox = mailbox;
    setup.registrations = registrations;
    setup.videoOutGate = {gateFlag, allVideoOutSlotsInstalled, quickVideoOutReady};
    setup.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    setup.mode = NativeIntegratedGnmMode::ProductionRing;
    setup.descriptorPolicy = GnmDescriptorPolicy::ObservedNeoTarget;
    setup.productionFlip = flip;
    setup.productionFlipOps = events.ops();
    setup.presenter = std::make_shared<GnmFramePresenter>(*mailbox, 1u, 1u);
    setup.owner = std::make_shared<GnmResourceOwner>(pool.memoryOps(), pool.publishOps());
    assert(setup.owner->acquire({256u, 512u, sizeof(GnmShaderTable), GnmMemoryPageBytes}) == GnmMemoryError::None);
    for (std::uint32_t index = 0u; index < (sixSlots ? 5u : 3u); ++index) {
        NativeIntegratedGnmFrameSet pair{};
        pair.presenter = std::make_shared<GnmFramePresenter>(*mailbox, 1u, index + 2u);
        pair.owner = std::make_shared<GnmResourceOwner>(pool.memoryOps(), pool.publishOps());
        assert(pair.owner->acquire({256u, 512u, sizeof(GnmShaderTable), GnmMemoryPageBytes}) == GnmMemoryError::None);
        setup.burstFrames.push_back(pair);
        setup.productionExtraFlips.push_back(std::make_shared<NativeFlipEventCompletion>());
    }
    PassiveImportSnapshot inspected{};
    assert(prepareNativeIntegratedGnmCallback(setup, inspected));
    NativeCallFixture initial;
    existingTail(initial);
    assert(submit(initial, 2u) == 37 && initial.rewritten == 0u);
    assert(winshipping_ps4_production_pass_trace.magic == 0x50534e57u && winshipping_ps4_production_pass_trace.version == 1u);
    assert(winshipping_ps4_production_pass_trace.callbacks.load() == 1u && winshipping_ps4_production_pass_trace.highestSeenFlipArg.load() == 2u);
    assert(winshipping_ps4_production_pass_trace.reasons[static_cast<std::size_t>(NativeProductionPassReason::InitialSurfaceBind)].load() == 1u);
    assert(!snapshotNativeProductionGnmStatus().initialSubmissionReady);
    assert(pollNativeProductionGnmCompletion());
    assert(snapshotNativeProductionGnmStatus().initialSubmissionReady);
    if (inactiveMailbox) {
        mailbox->close();
        NativeCallFixture inactive;
        existingTail(inactive);
        assert(submit(inactive, 3u) == 37 && inactive.rewritten == 0u);
        assert(winshipping_ps4_production_pass_trace.reasons[static_cast<std::size_t>(NativeProductionPassReason::FrameUnavailable)].load() == 0u);
        assert(winshipping_ps4_production_pass_trace.reasons[static_cast<std::size_t>(NativeProductionPassReason::AdapterPassThrough)].load() == 1u);
        assert(winshipping_ps4_production_pass_trace.adapterStages[static_cast<std::size_t>(GnmSubmitAdapterStage::PresenterRejected)].load() == 1u);
        assert(winshipping_ps4_production_pass_trace.presenterErrors[static_cast<std::size_t>(GnmFramePresentError::NoFrame)].load() == 1u);
        return 0;
    }
    if (slowReadyPoll) {
        events.blockQueue.store(1u, std::memory_order_release);
        std::thread worker([]() { pollNativeProductionGnmCompletion(); });
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!events.pollEntered.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        const bool entered = events.pollEntered.load(std::memory_order_acquire);
        if (entered) assert(!pollNativeProductionGnmCompletion());
        NativeCallFixture concurrent;
        existingTail(concurrent);
        const std::int32_t result = entered ? submit(concurrent, 3u) : -1;
        events.releasePoll.store(true, std::memory_order_release);
        worker.join();
        const auto status = snapshotNativeProductionGnmStatus();
        assert(entered && result == 37 && concurrent.rewritten == 1u && status.pendingSlots == 1u && !status.faulted);
        assert(status.skippedBusy == 0u && status.skippedDispatchLock == 0u && status.skippedHeldLock == 0u && status.skippedNoReadySlot == 0u);
        return 0;
    }
    if (changed || invalidStatus) {
        if (changed) {
            const std::uint32_t epoch = registrations->beginRegister(3);
            assert(epoch);
            assert(!pollNativeProductionGnmCompletion());
            assert(registrations->observeRegisterIfCurrent(epoch, registration(true)));
        } else {
            events.status = {1u, 1, 16, 0, 0};
            events.events.push_back(1);
            assert(!pollNativeProductionGnmCompletion());
            events.status = {1u, 1, 1, 0, 0};
        }
        const auto recovered = snapshotNativeProductionGnmStatus();
        const auto reason = changed ? NativeProductionFaultReason::RegistrationChanged : NativeProductionFaultReason::FlipStatusInvalid;
        assert(!recovered.faulted && !recovered.initialSubmissionReady && recovered.lastFaultReason == reason);
        assert(winshipping_ps4_production_fault_trace.preSubmitRebinds.load() == 1u);
        assert(winshipping_ps4_production_fault_trace.counts[static_cast<std::uint32_t>(reason)].load() == 1u);
        NativeCallFixture rebound;
        existingTail(rebound);
        assert(submit(rebound, 2u) == 37 && rebound.rewritten == 0u);
        assert(pollNativeProductionGnmCompletion());
        assert(snapshotNativeProductionGnmStatus().initialSubmissionReady && !snapshotNativeProductionGnmStatus().faulted);
        return 0;
    }
    auto& selected = setup.burstFrames[0];
    const auto fence = selected.owner->resources().fence->view();
    if (gateDuringPrepare) pool.gateToClearOnFlush = gateFlag.get();
    NativeCallFixture submitted;
    existingTail(submitted);
    submitted.reenter = reenterProduction;
    if (gateDuringPrepare) {
        assert(submit(submitted, 3u) == 37 && submitted.rewritten == 0u && selected.owner->ready() && selected.presenter->allRetired());
        assert(!snapshotNativeProductionGnmStatus().faulted && snapshotNativeProductionGnmStatus().pendingSlots == 0u && snapshotNativeProductionGnmStatus().accepted == 0u);
        pool.gateToClearOnFlush = nullptr;
        gateFlag->store(true, std::memory_order_release);
        NativeCallFixture recovered;
        existingTail(recovered);
        assert(submit(recovered, 3u) == 37 && recovered.rewritten == 1u && selected.owner->submitted() && snapshotNativeProductionGnmStatus().accepted == 1u);
        return 0;
    }
    assert(submit(submitted, 3u) == 37 && submitted.rewritten == 1u && selected.owner->submitted());
    if (reenterProduction) {
        assert(submitted.calls == 2u && winshipping_ps4_production_pass_trace.callbacks.load() == 3u);
        assert(winshipping_ps4_production_pass_trace.reasons[static_cast<std::size_t>(NativeProductionPassReason::DispatchingState)].load() == 1u);
        assert(snapshotNativeProductionGnmStatus().accepted == 1u && !snapshotNativeProductionGnmStatus().faulted);
        return 0;
    }
    assert(winshipping_ps4_production_pass_trace.callbacks.load() == 2u && winshipping_ps4_production_pass_trace.highestSeenFlipArg.load() == 3u);
    assert(winshipping_ps4_production_pass_trace.adapterStages[static_cast<std::size_t>(GnmSubmitAdapterStage::Rewritten)].load() == 1u);
    assert(snapshotNativeProductionGnmStatus().pendingSlots == 1u);
    if (slowPendingPoll) {
        events.blockQueue.store(2u, std::memory_order_release);
        std::thread worker([]() { pollNativeProductionGnmCompletion(); });
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!events.pollEntered.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        const bool entered = events.pollEntered.load(std::memory_order_acquire);
        NativeCallFixture concurrent;
        existingTail(concurrent);
        const std::int32_t result = entered ? submit(concurrent, 4u) : -1;
        events.releasePoll.store(true, std::memory_order_release);
        worker.join();
        assert(entered && result == 37 && concurrent.rewritten == 1u && snapshotNativeProductionGnmStatus().pendingSlots == 2u);
        return 0;
    }
    NativeCallFixture blocked;
    existingTail(blocked);
    assert(submit(blocked, 4u) == 37 && blocked.rewritten == 1u && setup.burstFrames[1].owner->submitted());
    assert(snapshotNativeProductionGnmStatus().pendingSlots == 2u);
    if (sixSlots) {
        for (std::uint64_t arg = 5u; arg <= 8u; ++arg) {
            NativeCallFixture next;
            existingTail(next);
            assert(submit(next, arg) == 37 && next.rewritten == 1u);
        }
        assert(snapshotNativeProductionGnmStatus().pendingSlots == 6u && snapshotNativeProductionGnmStatus().accepted == 6u);
        NativeCallFixture full;
        existingTail(full);
        assert(submit(full, 9u) == 37 && full.rewritten == 0u);
        const auto noReady = snapshotNativeProductionGnmStatus();
        assert(noReady.skippedBusy == 1u && noReady.skippedNoReadySlot == 1u && noReady.skippedDispatchLock == 0u && noReady.skippedHeldLock == 0u && noReady.skippedSurfaceMismatch == 0u);
        for (std::uint32_t generation = 1u; generation <= 6u; ++generation) {
            void* fenceAddress = pool.mapped[(generation - 1u) * GnmPresenterMemoryCount + 3u];
            assert(fenceAddress);
            __atomic_store_n(static_cast<std::uint64_t*>(fenceAddress), GnmSlotTicket{0u, 1u, generation}.completionValue(), __ATOMIC_RELEASE);
        }
        for (std::int64_t arg = 3; arg <= 9; ++arg) {
            events.status = {static_cast<std::uint32_t>(9 - arg), arg == 3 ? 4 : arg, arg == 3 ? 0 : 1, 0, 0};
            events.events.push_back(arg);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            pollNativeProductionGnmCompletion();
        }
        const auto status = snapshotNativeProductionGnmStatus();
        assert(!status.faulted && status.pendingSlots == 0u && status.retired == 6u && status.readySlots == 6u && status.coherentCompletionAvailable);
        return 0;
    }
    if (changedAfterSubmit) {
        assert(registrations->beginRegister(3));
        assert(!pollNativeProductionGnmCompletion());
        const auto faulted = snapshotNativeProductionGnmStatus();
        assert(faulted.faulted && faulted.pendingSlots == 2u && faulted.lastFaultReason == NativeProductionFaultReason::RegistrationChanged && selected.owner->submitted());
        assert(winshipping_ps4_production_fault_trace.preSubmitRebinds.load() == 0u);
        return 0;
    }
    if (ambiguous) {
        events.status = {2u, 4, 1, 0, 0};
        events.events.push_back(4);
        assert(!pollNativeProductionGnmCompletion());
        assert(snapshotNativeProductionGnmStatus().faulted && snapshotNativeProductionGnmStatus().pendingSlots == 2u && snapshotNativeProductionGnmStatus().completionAmbiguous == 1u && selected.owner->submitted());
        assert(snapshotNativeProductionGnmStatus().lastFaultReason == NativeProductionFaultReason::FlipCandidateMismatch && winshipping_ps4_production_fault_trace.counts[static_cast<std::uint32_t>(NativeProductionFaultReason::FlipCandidateMismatch)].load() == 1u);
        NativeCallFixture afterFault;
        existingTail(afterFault);
        assert(submit(afterFault, 5u) == 37 && afterFault.rewritten == 0u && selected.owner->submitted());
        return 0;
    }
    events.status = {0u, 4, 0, 0, 0};
    events.events.push_back(3);
    pollNativeProductionGnmCompletion();
    assert(selected.owner->submitted() && !snapshotNativeProductionGnmStatus().coherentCompletionAvailable);
    __atomic_store_n(static_cast<std::uint64_t*>(fence.cpuAddress), GnmSlotTicket{0u, 1u, 2u}.completionValue(), __ATOMIC_RELEASE);
    events.status = {100u, 4, 1, 0, 0};
    std::this_thread::sleep_for(std::chrono::milliseconds(2100));
    pollNativeProductionGnmCompletion();
    assert(selected.owner->submitted());
    assert(!snapshotNativeProductionGnmStatus().faulted && snapshotNativeProductionGnmStatus().pendingSlots == 2u);
    events.status = {0u, 4, 0, 0, 0};
    events.events.push_back(3);
    pollNativeProductionGnmCompletion();
    assert(selected.owner->submitted());
    events.status = {0u, 4, 1, 0, 0};
    events.events.push_back(4);
    if (slowFenceSample) {
        blockedFenceAddress.store(reinterpret_cast<std::uintptr_t>(fence.cpuAddress), std::memory_order_release);
        std::thread worker([]() { assert(pollNativeProductionGnmCompletion()); });
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!fenceReadEntered.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        const bool entered = fenceReadEntered.load(std::memory_order_acquire);
        NativeCallFixture concurrent;
        existingTail(concurrent);
        const std::int32_t result = entered ? submit(concurrent, 5u) : -1;
        releaseFenceRead.store(true, std::memory_order_release);
        worker.join();
        blockedFenceAddress.store(0u, std::memory_order_release);
        const auto status = snapshotNativeProductionGnmStatus();
        assert(entered && result == 37 && concurrent.rewritten == 1u && status.accepted == 3u && status.retired == 1u && status.pendingSlots == 2u && !status.faulted);
        assert(status.skippedBusy == 0u && winshipping_ps4_production_pass_trace.reasons[static_cast<std::size_t>(NativeProductionPassReason::DispatchLockBusy)].load() == 0u);
        return 0;
    }
    assert(pollNativeProductionGnmCompletion());
    const auto status = snapshotNativeProductionGnmStatus();
    assert(status.coherentCompletionAvailable && status.retired == 1u && status.readySlots == 3u && status.pendingSlots == 1u && !status.faulted && selected.owner->ready());
    NativeCallFixture later;
    existingTail(later);
    assert(submit(later, 5u) == 37 && later.rewritten == 1u && snapshotNativeProductionGnmStatus().accepted == 3u && setup.burstFrames[2].owner->submitted());
    NativeCallFixture third;
    existingTail(third);
    assert(submit(third, 6u) == 37 && third.rewritten == 1u && setup.owner->submitted());
    assert(snapshotNativeProductionGnmStatus().pendingSlots == 3u);
    NativeCallFixture full;
    existingTail(full);
    assert(submit(full, 7u) == 37 && full.rewritten == 1u && selected.owner->submitted());
    assert(snapshotNativeProductionGnmStatus().pendingSlots == 4u);
    NativeCallFixture noFreeSlot;
    existingTail(noFreeSlot);
    assert(submit(noFreeSlot, 8u) == 37 && noFreeSlot.rewritten == 0u);
    assert(snapshotNativeProductionGnmStatus().skippedNoReadySlot == 1u);
    const auto completeFence = [&](std::uint32_t generation, std::uint32_t sequence) {
        void* fenceAddress = pool.mapped[(generation - 1u) * GnmPresenterMemoryCount + 3u];
        assert(fenceAddress);
        __atomic_store_n(static_cast<std::uint64_t*>(fenceAddress), GnmSlotTicket{0u, sequence, generation}.completionValue(), __ATOMIC_RELEASE);
    };
    completeFence(3u, 1u);
    completeFence(4u, 1u);
    completeFence(1u, 1u);
    completeFence(2u, 2u);
    gateFlag->store(false, std::memory_order_release);
    for (std::int64_t arg = 5; arg <= 8; ++arg) {
        events.status = {0u, arg, 1, 0, 0};
        events.events.push_back(arg);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        pollNativeProductionGnmCompletion();
    }
    const auto drained = snapshotNativeProductionGnmStatus();
    assert(!drained.faulted && drained.retired == 5u && drained.pendingSlots == 0u);
    pollNativeProductionGnmCompletion();
    assert(!snapshotNativeProductionGnmStatus().faulted);
    NativeCallFixture gateClosed;
    existingTail(gateClosed);
    assert(submit(gateClosed, 9u) == 37 && gateClosed.rewritten == 0u);
    gateFlag->store(true, std::memory_order_release);
    const auto epoch = registrations->beginRegister(3);
    assert(epoch);
    assert(registrations->observeRegisterIfCurrent(epoch, registration(true)));
    NativeCallFixture mismatched;
    existingTail(mismatched);
    assert(submit(mismatched, 9u) == 37 && mismatched.rewritten == 0u);
    assert(snapshotNativeProductionGnmStatus().skippedSurfaceMismatch == 1u);
    assert(!pollNativeProductionGnmCompletion() && !snapshotNativeProductionGnmStatus().faulted);
    NativeCallFixture rebound;
    existingTail(rebound);
    assert(submit(rebound, 9u) == 37 && rebound.rewritten == 0u);
    assert(pollNativeProductionGnmCompletion() && snapshotNativeProductionGnmStatus().initialSubmissionReady);
    NativeCallFixture recycled;
    existingTail(recycled);
    assert(submit(recycled, 10u) == 37 && recycled.rewritten == 1u && snapshotNativeProductionGnmStatus().accepted == 6u && snapshotNativeProductionGnmStatus().pendingSlots == 1u);
    return 0;
}

int testExistingTailOnce() {
    Pool pool;
    auto owner = std::make_shared<GnmResourceOwner>(pool.memoryOps(), pool.publishOps());
    auto registrations = std::make_shared<VideoOutRegistrationTracker>();
    auto mailbox = std::make_shared<FrameMailbox>();
    assert(owner->acquire({0x200000u, 0x2000u, 0x1000u, 0x8000u}) == GnmMemoryError::None);
    assert(mailbox->open({1920u, 1080u}));
    assert(registrations->observeRegister(registration()));
    auto presenter = std::make_shared<GnmFramePresenter>(*mailbox, 1u, 9u);
    auto gateFlag = std::make_shared<std::atomic<bool>>(true);
    std::array<std::uint32_t, 128> shaderWords{};
    shaderWords[0] = 0x8F058804u;
    NativeIntegratedGnmSetup setup{};
    setup.mailbox = mailbox;
    setup.registrations = registrations;
    setup.presenter = presenter;
    setup.owner = owner;
    setup.videoOutGate = {gateFlag, allVideoOutSlotsInstalled, quickVideoOutReady};
    setup.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    setup.mode = NativeIntegratedGnmMode::ExistingGameTerminalOnce;
    PassiveImportSnapshot inspected{};
    assert(owner->firstUseEligible() && presenter->firstUseEligible());
    setup.completedGpuSerialVerified = true;
    assert(!prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 0u);
    setup.completedGpuSerialVerified = false;
    setup.completedGpuSerial = 1u;
    assert(!prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 0u);
    setup.completedGpuSerial = 0u;
    setup.terminalFence = std::make_shared<NativeGnmTerminalFence>(pool.memoryOps());
    assert(!prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 0u);
    setup.terminalFence.reset();
    assert(prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 1u && owner->processLifetimePinned());
    NativeCallFixture noFrame;
    existingTail(noFrame);
    NativeFirstDisplayEvent firstSubmit{};
    assert(!firstGnmSubmitEvent.snapshot(firstSubmit));
    assert(submit(noFrame) == 37 && noFrame.calls == 1u && noFrame.rewritten == 0u && owner->ready());
    NativeGnmSubmitTraceRecord noFrameTrace{};
    assert(winshipping_ps4_gnm_submit_trace.snapshot(0u, noFrameTrace) && noFrameTrace.dispatchStage == NativeGnmDispatchStage::FrameUnavailable && noFrameTrace.adapter.stage == GnmSubmitAdapterStage::NotInvoked && noFrameTrace.before.fullReadable && noFrameTrace.after.fullReadable);
    assert(firstGnmSubmitEvent.snapshot(firstSubmit) && firstSubmit.kind == NativeFirstDisplayEventKind::GnmSubmit && firstSubmit.order != 0u && firstSubmit.handle == 3 && firstSubmit.index == 1 && firstSubmit.count == 2 && firstSubmit.result == NativeFirstDisplayResultUnknown && firstSubmit.surfaceTracked && firstSubmit.callbackArmed);
    const auto frame = raster();
    assert(mailbox->publish(frame.data(), frame.size()));
    NativeCallFixture wrongMarker;
    assert(submit(wrongMarker) == 37 && wrongMarker.calls == 1u && wrongMarker.rewritten == 0u && owner->ready());
    NativeGnmSubmitTraceRecord wrongMarkerTrace{};
    assert(winshipping_ps4_gnm_submit_trace.snapshot(1u, wrongMarkerTrace) && wrongMarkerTrace.dispatchStage == NativeGnmDispatchStage::AdapterCalled && wrongMarkerTrace.adapter.stage == GnmSubmitAdapterStage::ExistingTailRejected && wrongMarkerTrace.adapter.tailError == GnmExistingTerminalError::UnsupportedMarker && !wrongMarkerTrace.before.fullReadable && !wrongMarkerTrace.after.fullReadable);
    NativeCallFixture badToken;
    existingTail(badToken);
    badToken.lastDcb[36] = 0u;
    assert(submit(badToken) == 37 && badToken.calls == 1u && badToken.rewritten == 0u && owner->ready());
    NativeGnmSubmitTraceRecord badTokenTrace{};
    assert(winshipping_ps4_gnm_submit_trace.snapshot(2u, badTokenTrace) && badTokenTrace.dispatchStage == NativeGnmDispatchStage::AdapterCalled && badTokenTrace.adapter.stage == GnmSubmitAdapterStage::ExistingTailRejected && badTokenTrace.adapter.tailError == GnmExistingTerminalError::InvalidToken);
    registrations->observeUnregister(0, 3, 0);
    NativeCallFixture staleSurface;
    existingTail(staleSurface);
    assert(submit(staleSurface) == 37 && staleSurface.calls == 1u && staleSurface.rewritten == 0u && owner->ready());
    NativeGnmSubmitTraceRecord staleSurfaceTrace{};
    assert(winshipping_ps4_gnm_submit_trace.snapshot(3u, staleSurfaceTrace) && staleSurfaceTrace.dispatchStage == NativeGnmDispatchStage::SurfaceUnavailable && staleSurfaceTrace.adapter.stage == GnmSubmitAdapterStage::NotInvoked);
    assert(registrations->observeRegister(registration()));
    NativeCallFixture selected;
    existingTail(selected);
    selected.reenter = true;
    selected.captureSubmittedTail = true;
    const auto originalTail = selected.lastDcb;
    assert(submit(selected) == 37 && selected.calls == 2u && selected.rewritten == 1u && selected.count == 2u && owner->submitted() && !presenter->allRetired());
    assert(!owner->firstUseEligible() && !presenter->firstUseEligible());
    for (std::size_t index = 0; index < selected.submittedTail.size(); ++index) assert(selected.submittedTail[index] == originalTail[32u + index]);
    const auto held = snapshotNativeIntegratedGnmHeldPresent();
    assert(held && !held->terminalFence.address && !held->terminalFence.token && !pollNativeIntegratedGnmTerminalObservation());
    NativeCallFixture later;
    existingTail(later);
    assert(submit(later) == 37 && later.calls == 1u && later.rewritten == 0u && owner->submitted() && !presenter->allRetired());
    const auto stillHeld = snapshotNativeIntegratedGnmHeldPresent();
    assert(stillHeld && stillHeld->ticket.sequence == held->ticket.sequence && owner->releaseUnsubmitted() == GnmMemoryError::LifetimePinned);
    assert(!prepareNativeIntegratedGnmCallback(setup, inspected));
    return 0;
}

int testExistingTailBurst(bool expireEarly, bool expireDuringPrepare) {
    Pool pool;
    auto registrations = std::make_shared<VideoOutRegistrationTracker>();
    auto mailbox = std::make_shared<FrameMailbox>();
    assert(mailbox->open({1920u, 1080u}));
    const auto frame = raster();
    assert(mailbox->publish(frame.data(), frame.size()));
    assert(registrations->observeRegister(registration(true)));
    auto gateFlag = std::make_shared<std::atomic<bool>>(true);
    std::array<std::uint32_t, 128> shaderWords{};
    shaderWords[0] = 0x8F058804u;
    NativeIntegratedGnmSetup setup{};
    setup.mailbox = mailbox;
    setup.registrations = registrations;
    setup.videoOutGate = {gateFlag, allVideoOutSlotsInstalled, quickVideoOutReady};
    setup.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    setup.mode = NativeIntegratedGnmMode::ExistingGameTerminalBurst;
    setup.descriptorPolicy = GnmDescriptorPolicy::ObservedNeoTarget;
    std::atomic<std::uint64_t> syntheticNow{1000000000ull};
    if (expireEarly || expireDuringPrepare) {
        setup.burstDelaySeconds = expireEarly ? 45u : 0u;
        setup.burstClock = {&syntheticNow, [](void* context) { return static_cast<std::atomic<std::uint64_t>*>(context)->load(std::memory_order_acquire); }};
    }
    setup.presenter = std::make_shared<GnmFramePresenter>(*mailbox, 1u, 1u);
    setup.owner = std::make_shared<GnmResourceOwner>(pool.memoryOps(), pool.publishOps());
    assert(setup.owner->acquire({256u, 512u, sizeof(GnmShaderTable), GnmMemoryPageBytes}) == GnmMemoryError::None);
    for (std::uint32_t index = 0u; index < 2u; ++index) {
        NativeIntegratedGnmFrameSet pair{};
        pair.presenter = std::make_shared<GnmFramePresenter>(*mailbox, 1u, index + 2u);
        pair.owner = std::make_shared<GnmResourceOwner>(pool.memoryOps(), pool.publishOps());
        assert(pair.owner->acquire({256u, 512u, sizeof(GnmShaderTable), GnmMemoryPageBytes}) == GnmMemoryError::None);
        setup.burstFrames.push_back(pair);
    }
    PassiveImportSnapshot inspected{};
    NativeIntegratedGnmSetup invalid = setup;
    invalid.burstFrames[1] = invalid.burstFrames[0];
    assert(!prepareNativeIntegratedGnmCallback(invalid, inspected) && inspectionCalls == 0u);
    assert(prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 1u);
    assert(winshipping_ps4_gnm_burst_trace.magic == 0x42574e47u && winshipping_ps4_gnm_burst_trace.version == 2u && winshipping_ps4_gnm_burst_trace.stage.load() == 1u && winshipping_ps4_gnm_burst_trace.targetFrames.load() == 3u);
    assert(setup.owner->processLifetimePinned());
    for (const auto& pair : setup.burstFrames) assert(pair.owner->processLifetimePinned());
    NativeCallFixture rejected;
    assert(submit(rejected) == 37 && rejected.calls == 1u && !rejected.rewritten && winshipping_ps4_gnm_burst_trace.retainedPairs.load() == 0u);
    if (expireDuringPrepare) {
        pool.clockToAdvanceOnFlush = &syntheticNow;
        pool.clockAdvanceValue = 4000000000ull;
        NativeCallFixture delayed;
        existingTail(delayed);
        assert(submit(delayed) == 37 && delayed.calls == 1u && !delayed.rewritten && setup.owner->ready() && winshipping_ps4_gnm_burst_trace.expired.load() == 1u && winshipping_ps4_gnm_burst_trace.stage.load() == 5u && winshipping_ps4_gnm_burst_trace.retainedPairs.load() == 1u && winshipping_ps4_gnm_burst_trace.accepted.load() == 0u);
        assert(winshipping_ps4_gnm_burst_trace.lastPath.load() == static_cast<std::uint32_t>(GnmSubmitAdapterPath::PassThroughWithRetainedTicket) && winshipping_ps4_gnm_burst_trace.lastAdapterStage.load() == static_cast<std::uint32_t>(GnmSubmitAdapterStage::OwnerAttemptRejected));
        NativeCallFixture later;
        existingTail(later);
        assert(submit(later) == 37 && later.calls == 1u && !later.rewritten && winshipping_ps4_gnm_burst_trace.retainedPairs.load() == 1u);
        return 0;
    }
    if (expireEarly) {
        assert(winshipping_ps4_gnm_burst_trace.stage.load() == 2u && winshipping_ps4_gnm_burst_trace.delayPasses.load() == 1u && winshipping_ps4_gnm_burst_trace.adapterCalls.load() == 0u);
        syntheticNow.store(46000000000ull, std::memory_order_release);
    }
    std::array<std::uint64_t, 3> commandAddresses{};
    const std::array<std::shared_ptr<GnmResourceOwner>, 3> owners{{setup.owner, setup.burstFrames[0].owner, setup.burstFrames[1].owner}};
    for (std::size_t index = 0u; index < (expireEarly ? 1u : owners.size()); ++index) {
        const auto resources = owners[index]->resources();
        assert(resources.commands);
        commandAddresses[index] = resources.commands->view().gpuAddress;
        NativeCallFixture selected;
        existingTail(selected);
        assert(submit(selected) == 37 && selected.calls == 1u && selected.rewritten == 1u && owners[index]->submitted());
        assert(winshipping_ps4_gnm_burst_trace.retainedPairs.load() == index + 1u && winshipping_ps4_gnm_burst_trace.rewritten.load() == index + 1u && winshipping_ps4_gnm_burst_trace.accepted.load() == index + 1u);
        for (std::size_t earlier = 0u; earlier < index; ++earlier) assert(commandAddresses[index] != commandAddresses[earlier]);
    }
    if (expireEarly) {
        syntheticNow.store(49000000000ull, std::memory_order_release);
        NativeCallFixture expired;
        existingTail(expired);
        assert(submit(expired) == 37 && expired.calls == 1u && !expired.rewritten && winshipping_ps4_gnm_burst_trace.stage.load() == 5u && winshipping_ps4_gnm_burst_trace.expired.load() == 1u && winshipping_ps4_gnm_burst_trace.retainedPairs.load() == 1u);
        assert(owners[0]->submitted() && owners[1]->ready() && owners[2]->ready());
        NativeCallFixture later;
        existingTail(later);
        assert(submit(later) == 37 && later.calls == 1u && !later.rewritten && winshipping_ps4_gnm_burst_trace.adapterCalls.load() == 1u);
        for (const auto& owner : owners) assert(owner->releaseUnsubmitted() == GnmMemoryError::LifetimePinned);
        return 0;
    }
    assert(winshipping_ps4_gnm_burst_trace.stage.load() == 4u && winshipping_ps4_gnm_burst_trace.exhausted.load() == 1u && winshipping_ps4_gnm_burst_trace.firstEligibleNs.load() && winshipping_ps4_gnm_burst_trace.firstAttemptNs.load() && winshipping_ps4_gnm_burst_trace.lastAcceptedNs.load());
    assert(winshipping_ps4_gnm_burst_trace.lastSurfaceAddress.load() == 0x20c1000000ull && winshipping_ps4_gnm_burst_trace.lastFenceAddress.load() && winshipping_ps4_gnm_burst_trace.lastHandle.load() == 3u && winshipping_ps4_gnm_burst_trace.lastIndex.load() == 1u);
    assert(winshipping_ps4_gnm_burst_trace.surfaceAddress1.load() == 0x20c1000000ull && winshipping_ps4_gnm_burst_trace.surfaceHandle1.load() == 3u && winshipping_ps4_gnm_burst_trace.surfaceGeneration1.load() != 0u);
    assert(winshipping_ps4_gnm_burst_trace.lastAdapterStage.load() == static_cast<std::uint32_t>(GnmSubmitAdapterStage::Rewritten) && winshipping_ps4_gnm_burst_trace.lastPath.load() == static_cast<std::uint32_t>(GnmSubmitAdapterPath::Rewritten) && winshipping_ps4_gnm_burst_trace.lastPresenterError.load() == static_cast<std::uint32_t>(GnmFramePresentError::None) && winshipping_ps4_gnm_burst_trace.lastOriginalResult.load() == 37);
    NativeCallFixture exhausted;
    existingTail(exhausted);
    assert(submit(exhausted) == 37 && exhausted.calls == 1u && !exhausted.rewritten && winshipping_ps4_gnm_burst_trace.retainedPairs.load() == 3u);
    for (const auto& owner : owners) assert(owner->releaseUnsubmitted() == GnmMemoryError::LifetimePinned);
    return 0;
}

std::optional<GnmTerminalCompletionProof> terminalProofFor(const GnmPreparedPresent& prepared, const GnmCompletionBinding& binding, const NativeGnmTerminalObservationReport& report) {
    if (!sameGnmCompletionIdentity(prepared.completionIdentity, binding.identity) || prepared.terminalFence.address != binding.terminalFenceAddress || prepared.terminalFence.token != binding.terminalToken || prepared.packet.overlayIndex >= prepared.packet.count) return std::nullopt;
    if (!report.freshCandidate() || !sameGnmCompletionIdentity(report.binding.identity, binding.identity)) return std::nullopt;
    GnmCompletionProtocol protocol;
    if (!protocol.arm(binding)) return std::nullopt;
    const auto& before = report.beforeDriver;
    const auto& after = report.afterDriver;
    if (before[0] != 0xC03E1000u || before[1] != 0x68750781u || before[2] != static_cast<std::uint32_t>(binding.terminalFenceAddress) || before[3] != static_cast<std::uint32_t>(binding.terminalFenceAddress >> 32) || before[4] != binding.terminalToken || before[5] != 0x28u) return std::nullopt;
    const GnmTerminalCompletionObservation observation{binding.identity, before.data(), after.data(), before.size(), binding.terminalToken, binding.terminalToken, true, true, true, true};
    if (protocol.markSubmissionAttempted(binding.identity) != GnmCompletionError::None || protocol.markOriginalReturned(binding.identity, true) != GnmCompletionError::None || protocol.observeTerminal(observation) != GnmCompletionError::None) return std::nullopt;
    return protocol.overlayLeaseProof(binding.identity);
}

}

namespace Winshipping::Ps4::Ingame {

bool inspectNativeGnmSubmitAndFlipImport(decltype(&sceGnmSubmitAndFlipCommandBuffers) callback, PassiveImportSnapshot& output) {
    assert(callback == &winshipping_ps4_integrated_gnm_submit);
    ++inspectionCalls;
    output.originalTarget = reinterpret_cast<std::uint64_t>(&fakeOriginal);
    output.callbackAddress = reinterpret_cast<std::uint64_t>(callback);
    return true;
}

GnmSubmitReadOps makeNativeGnmSubmitReadOps() { return {nullptr, protectedRead, readable}; }

}

int main(int argc, char** argv) {
    using namespace Winshipping::Ps4::Ingame;
    if (argc == 2 && std::strcmp(argv[1], "production-ring") == 0) return testProductionRing(false);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-six-slots") == 0) return testProductionRing(false, false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-gate-before-attempt") == 0) return testProductionRing(false, false, false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-poll-race") == 0) return testProductionRing(false, false, false, false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-ready-poll-race") == 0) return testProductionRing(false, false, false, false, false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-fence-read-race") == 0) return testProductionRing(false, false, false, false, false, false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-reentrant-submit") == 0) return testProductionRing(false, false, false, false, false, false, false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-inactive-mailbox") == 0) return testProductionRing(false, false, false, false, false, false, false, false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-ambiguous") == 0) return testProductionRing(true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-rebind") == 0) return testProductionRing(false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-invalid-status") == 0) return testProductionRing(false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "production-ring-post-submit-change") == 0) return testProductionRing(false, false, false, true);
    if (argc == 2 && std::strcmp(argv[1], "existing-tail-once") == 0) return testExistingTailOnce();
    if (argc == 2 && std::strcmp(argv[1], "existing-tail-burst") == 0) return testExistingTailBurst(false, false);
    if (argc == 2 && std::strcmp(argv[1], "existing-tail-burst-expiry") == 0) return testExistingTailBurst(true, false);
    if (argc == 2 && std::strcmp(argv[1], "existing-tail-burst-prepare-expiry") == 0) return testExistingTailBurst(false, true);
    const bool gateRace = argc == 2 && std::strcmp(argv[1], "gate-race") == 0;
    const bool coldStart = argc == 2 && std::strcmp(argv[1], "cold-start") == 0;
    const bool observationFail = argc == 2 && std::strcmp(argv[1], "observation-fail") == 0;
    const bool pendingTail = argc == 2 && std::strcmp(argv[1], "pending-tail") == 0;
    {
        Pool racePool;
        GnmResourceOwner raceOwner(racePool.memoryOps(), racePool.publishOps());
        assert(raceOwner.acquire({0x200000u, 0x2000u, 0x1000u, 0x8000u}) == GnmMemoryError::None);
        std::atomic<bool> start{false};
        bool pinned{};
        GnmMemoryError released{GnmMemoryError::InvalidRequest};
        std::thread pinThread([&] { while (!start.load(std::memory_order_acquire)) {} pinned = raceOwner.pinProcessLifetime(); });
        std::thread releaseThread([&] { while (!start.load(std::memory_order_acquire)) {} released = raceOwner.releaseUnsubmitted(); });
        start.store(true, std::memory_order_release);
        pinThread.join();
        releaseThread.join();
        assert((pinned && released == GnmMemoryError::LifetimePinned && raceOwner.ready()) || (!pinned && released == GnmMemoryError::None && !raceOwner.ready()));
    }
    Pool pool;
    auto owner = std::make_shared<GnmResourceOwner>(pool.memoryOps(), pool.publishOps());
    auto registrations = std::make_shared<VideoOutRegistrationTracker>();
    auto mailbox = std::make_shared<FrameMailbox>();
    assert(mailbox->open({1920u, 1080u}));
    const auto frame = raster();
    if (!coldStart) assert(mailbox->publish(frame.data(), frame.size()));
    auto presenter = std::make_shared<GnmFramePresenter>(*mailbox, 2u, 9u);
    auto terminal = std::make_shared<NativeGnmTerminalFence>(pool.memoryOps());
    assert(terminal->acquire() == GnmMemoryError::None);
    std::memset(terminal->view().cpuAddress, 0, GnmMemoryPageBytes);
    auto gateFlag = std::make_shared<std::atomic<bool>>(true);
    std::array<std::uint32_t, 128> shaderWords{};
    shaderWords[0] = 0x8F058804u;
    NativeIntegratedGnmSetup setup{};
    setup.mailbox = mailbox;
    setup.registrations = registrations;
    setup.presenter = presenter;
    setup.owner = owner;
    setup.terminalFence = terminal;
    setup.terminalReads = {&pool, terminalReadable, terminalRead};
    setup.terminalTailReads = {nullptr, terminalTailReadable, protectedRead};
    setup.videoOutGate = {gateFlag, allVideoOutSlotsInstalled, quickVideoOutReady};
    setup.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    setup.completedGpuSerialVerified = true;
    PassiveImportSnapshot inspected{};
    auto wrongMailbox = std::make_shared<FrameMailbox>();
    assert(wrongMailbox->open({1920u, 1080u}));
    assert(wrongMailbox->publish(frame.data(), frame.size()));
    setup.mailbox = wrongMailbox;
    assert(!prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 0u);
    setup.mailbox = mailbox;
    assert(!prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 0u);
    assert(owner->acquire({0x200000u, 0x2000u, 0x1000u, 0x8000u}) == GnmMemoryError::None);
    assert(prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 1u && inspected.originalTarget == reinterpret_cast<std::uint64_t>(&fakeOriginal));
    assert(owner->releaseUnsubmitted() == GnmMemoryError::LifetimePinned);
    assert(!prepareNativeIntegratedGnmCallback(setup, inspected) && inspectionCalls == 1u);

    NativeCallFixture unknown;
    NativeFirstDisplayEvent firstSubmit{};
    assert(!firstGnmSubmitEvent.snapshot(firstSubmit));
    assert(submit(unknown) == 37 && unknown.calls == 1u && unknown.rewritten == 0u && owner->ready());
    NativeGnmSubmitTraceRecord firstTrace{};
    assert(winshipping_ps4_gnm_submit_trace.snapshot(0u, firstTrace) && firstTrace.sequence == 1u && firstTrace.handle == 3u && firstTrace.index == 1u && firstTrace.count == 2u && firstTrace.originalResult == 37 && firstTrace.path == GnmSubmitAdapterPath::PassThrough && !firstTrace.holdsTicket);
    assert(firstTrace.dispatchStage == (coldStart ? NativeGnmDispatchStage::FrameUnavailable : NativeGnmDispatchStage::SurfaceUnavailable) && firstTrace.adapter.stage == GnmSubmitAdapterStage::NotInvoked);
    assert(firstTrace.before.readable && firstTrace.before.header == 0xC03E1000u && firstTrace.before.marker == 0x68750777u && firstTrace.after.readable && firstTrace.after.marker == firstTrace.before.marker);
    assert(firstGnmSubmitEvent.snapshot(firstSubmit) && firstSubmit.kind == NativeFirstDisplayEventKind::GnmSubmit && firstSubmit.order != 0u && firstSubmit.handle == 3 && firstSubmit.index == 1 && firstSubmit.count == 2 && firstSubmit.result == NativeFirstDisplayResultUnknown && !firstSubmit.surfaceTracked && firstSubmit.callbackArmed);
    std::uint32_t logged = 0u;
    drainNativeFirstDisplayEvents([&](const NativeFirstDisplayEvent& event) { assert(event.order == firstSubmit.order); ++logged; });
    drainNativeFirstDisplayEvents([&](const NativeFirstDisplayEvent&) { ++logged; });
    assert(logged == 1u);
    assert(registrations->observeRegister(registration()));
    if (coldStart) {
        NativeCallFixture beforeFirstFrame;
        assert(submit(beforeFirstFrame) == 37 && beforeFirstFrame.calls == 1u && beforeFirstFrame.rewritten == 0u && owner->ready() && pool.flushed == 0u);
        assert(mailbox->publish(frame.data(), frame.size()));
    }
    gateFlag->store(false, std::memory_order_release);
    NativeCallFixture partialObservers;
    assert(submit(partialObservers) == 37 && partialObservers.calls == 1u && partialObservers.rewritten == 0u && owner->ready());
    gateFlag->store(true, std::memory_order_release);
    if (observationFail) {
        failTerminalTailRead = true;
        NativeCallFixture rejectedObservation;
        assert(submit(rejectedObservation) == 37 && rejectedObservation.calls == 1u && rejectedObservation.rewritten == 0u && owner->ready() && presenter->allRetired() && !terminal->snapshotBinding() && !snapshotNativeIntegratedGnmHeldPresent() && !pollNativeIntegratedGnmTerminalObservation());
        failTerminalTailRead = false;
    }
    if (gateRace) pool.gateToClearOnFlush = gateFlag.get();
    NativeCallFixture selected;
    selected.reenter = true;
    selected.patchTerminalTail = true;
    selected.delayTerminalWrite = pendingTail;
    selected.terminalWord = static_cast<std::uint32_t*>(terminal->view().cpuAddress);
    assert(submit(selected) == 37 && selected.calls == 2u && selected.rewritten == (gateRace ? 0u : 1u) && selected.count == 2u && selected.flipArg == FlipArg);
    assert((gateRace ? owner->ready() : owner->submitted()) && pool.flushed == (observationFail ? 2u : 1u));
    const auto held = snapshotNativeIntegratedGnmHeldPresent();
    assert(held && held->completionIdentity.flipArg == FlipArg && held->terminalFence.address == terminal->view().gpuAddress && held->terminalFence.token);
    const auto firstBinding = terminal->snapshotBinding();
    assert(firstBinding && sameGnmCompletionIdentity(firstBinding->identity, held->completionIdentity) && firstBinding->terminalFenceAddress == held->terminalFence.address && firstBinding->terminalToken == held->terminalFence.token && firstBinding->preSubmitFenceValue == 0u);
    if (gateRace) {
        assert(!pollNativeIntegratedGnmTerminalObservation());
        assert(terminal->sampleAfterReturn(setup.terminalReads).error == NativeGnmTerminalReadError::InvalidState);
        assert(owner->ready() && !presenter->allRetired());
    } else {
        if (pendingTail) {
            const auto pending = pollNativeIntegratedGnmTerminalObservation();
            assert(pending && pending->error == NativeGnmTerminalObservationError::FencePending && !pending->freshCandidate());
            __atomic_store_n(static_cast<std::uint32_t*>(terminal->view().cpuAddress), firstBinding->terminalToken, __ATOMIC_RELEASE);
        }
        const auto observed = pollNativeIntegratedGnmTerminalObservation();
        assert(observed && observed->freshCandidate() && observed->binding.terminalToken == firstBinding->terminalToken);
        assert(terminal->sampleAfterReturn(setup.terminalReads).error == NativeGnmTerminalReadError::InvalidState);
        const auto proof = terminalProofFor(*held, *firstBinding, *observed);
        assert(proof);
        const auto receipt = presenter->retireVerifiedTerminal(*held, *proof);
        assert(receipt);
        gateFlag->store(false, std::memory_order_release);
        assert(!rearmNativeIntegratedGnmCallback(*proof, *receipt) && owner->submitted());
        gateFlag->store(true, std::memory_order_release);
        assert(rearmNativeIntegratedGnmCallback(*proof, *receipt) && owner->ready() && !snapshotNativeIntegratedGnmHeldPresent());
        assert(!rearmNativeIntegratedGnmCallback(*proof, *receipt));
        NativeCallFixture second;
        second.patchTerminalTail = true;
        second.terminalWord = static_cast<std::uint32_t*>(terminal->view().cpuAddress);
        assert(submit(second) == 37 && second.calls == 1u && second.rewritten == 1u && owner->submitted() && pool.flushed == (observationFail ? 3u : 2u));
        const auto secondHeld = snapshotNativeIntegratedGnmHeldPresent();
        const auto secondBinding = terminal->snapshotBinding();
        assert(secondHeld && secondHeld->ticket.sequence != held->ticket.sequence && secondBinding && secondBinding->terminalToken > firstBinding->terminalToken && secondBinding->preSubmitFenceValue == firstBinding->terminalToken);
        const auto secondObserved = pollNativeIntegratedGnmTerminalObservation();
        assert(secondObserved && secondObserved->freshCandidate() && secondObserved->binding.terminalToken == secondBinding->terminalToken);
        assert(!rearmNativeIntegratedGnmCallback(*proof, *receipt) && owner->submitted());
    }
    assert(owner->releaseUnsubmitted() == GnmMemoryError::LifetimePinned);
    std::weak_ptr<GnmResourceOwner> retainedOwner = owner;
    std::weak_ptr<NativeGnmTerminalFence> retainedTerminal = terminal;
    std::weak_ptr<FrameMailbox> retainedMailbox = mailbox;
    std::weak_ptr<VideoOutRegistrationTracker> retainedRegistrations = registrations;
    std::weak_ptr<std::atomic<bool>> retainedGate = gateFlag;
    setup = {};
    owner.reset();
    terminal.reset();
    presenter.reset();
    registrations.reset();
    mailbox.reset();
    gateFlag.reset();
    assert(retainedOwner.lock() && retainedTerminal.lock() && retainedMailbox.lock() && retainedRegistrations.lock() && retainedGate.lock());
    NativeCallFixture later;
    assert(submit(later) == 37 && later.calls == 1u && later.rewritten == 0u && pool.flushed == (gateRace ? 1u : observationFail ? 3u : 2u));
    return 0;
}
