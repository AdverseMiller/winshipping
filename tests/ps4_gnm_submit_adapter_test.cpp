#include "platform/ps4/display/ingame/GnmSubmitAdapter.hpp"
#include "platform/ps4/display/ingame/GnmResourceOwner.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <future>
#include <thread>
#include <vector>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct OriginalCapture {
    std::int32_t result{};
    std::uint32_t calls{};
    std::uint32_t count{};
    void** direct{};
    std::uint32_t* directBytes{};
    void** compute{};
    std::uint32_t* computeBytes{};
    std::uint32_t handle{};
    std::uint32_t index{};
    std::array<void*, MaximumIntegratedBuffers> copiedDirect{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> copiedBytes{};
    std::array<void*, MaximumIntegratedBuffers> copiedCompute{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> copiedComputeBytes{};
    bool copyArrays{};
    VideoOutRegistrationTracker* nestedTracker{};
    bool nestedMutationAllowed{};
};

struct ReadContext { const void* failSource{}; const void* tornSource{}; std::uintptr_t deniedStart{}; std::uintptr_t deniedEnd{}; std::uint32_t calls{}; std::uint32_t readableCalls{}; std::uint32_t tornReads{}; };
struct PublishContext { VideoOutRegistrationTracker* registrations{}; bool invalidate{}; bool fail{}; std::uint32_t calls{}; };
struct AttemptContext { OriginalCapture* original{}; bool allow{true}; std::uint32_t calls{}; std::uint32_t originalCallsAtMark{}; };
struct TerminalCapture {
    OriginalCapture* original{};
    VideoOutRegistrationTracker* registrations{};
    std::uint32_t arms{};
    std::uint32_t cancels{};
    std::uint32_t marks{};
    std::uint32_t returns{};
    std::uint32_t originalCallsAtMark{};
    std::uint32_t originalCallsAtReturn{};
    bool allowArm{true};
    bool allowCancel{true};
    bool allowMark{true};
    bool invalidateOnArm{};
    bool mutateToken{};
    bool originalAccepted{};
};
struct BlockingOriginal { std::promise<void> entered{}; std::future<void> release{}; std::atomic<std::uint32_t> calls{}; };

struct DirectPool {
    std::array<void*, 5> mapped{};
    std::uint32_t allocations{};
    std::uint32_t flushes{};

    ~DirectPool() { for (void* address : mapped) std::free(address); }

    static std::int32_t allocate(void* opaque, std::size_t, std::size_t alignment, GnmDirectMemoryType, std::uint64_t& offset) {
        auto& pool = *static_cast<DirectPool*>(opaque);
        if (alignment != GnmMemoryPageBytes || pool.allocations >= pool.mapped.size()) return -1;
        offset = 0x100000u + static_cast<std::uint64_t>(pool.allocations++) * 0x1000000u;
        return 0;
    }

    static std::int32_t map(void* opaque, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
        auto& pool = *static_cast<DirectPool*>(opaque);
        if (!output || protection != GnmCpuGpuReadWrite || alignment != GnmMemoryPageBytes || offset < 0x100000u || (offset - 0x100000u) % 0x1000000u) return -1;
        const std::size_t index = static_cast<std::size_t>((offset - 0x100000u) / 0x1000000u);
        if (index >= pool.mapped.size() || pool.mapped[index]) return -1;
        pool.mapped[index] = std::aligned_alloc(GnmMemoryPageBytes, bytes);
        *output = pool.mapped[index];
        return *output ? 0 : -1;
    }

    static bool verify(void* opaque, void* address, std::size_t bytes, std::uint32_t protection) {
        auto& pool = *static_cast<DirectPool*>(opaque);
        if (!address || !bytes || protection != GnmCpuGpuReadWrite) return false;
        for (void* mappedAddress : pool.mapped) {
            if (mappedAddress == address) return true;
        }
        return false;
    }

    static std::int32_t unmap(void* opaque, void* address, std::size_t) {
        auto& pool = *static_cast<DirectPool*>(opaque);
        for (void*& mappedAddress : pool.mapped) {
            if (mappedAddress != address) continue;
            std::free(mappedAddress);
            mappedAddress = nullptr;
            return 0;
        }
        return -1;
    }

    static std::int32_t release(void*, std::uint64_t, std::size_t) { return 0; }
    static bool verifyPublish(void* opaque, const GnmMemoryView& view) { return verify(opaque, view.cpuAddress, view.usableBytes, GnmCpuGpuReadWrite); }
    static void flush(void* opaque) { ++static_cast<DirectPool*>(opaque)->flushes; }

    GnmMemoryOps memoryOps() { return {this, nullptr, allocate, map, verify, unmap, release}; }
    GnmPublishOps publishOps() { return {this, verifyPublish, flush}; }
};

std::int32_t originalCall(void* opaque, const GnmSubmitCall& call) {
    auto& capture = *static_cast<OriginalCapture*>(opaque);
    ++capture.calls;
    capture.count = call.count;
    capture.direct = call.direct;
    capture.directBytes = call.directBytes;
    capture.compute = call.compute;
    capture.computeBytes = call.computeBytes;
    capture.handle = call.handle;
    capture.index = call.index;
    if (capture.nestedTracker) {
        auto mutation = capture.nestedTracker->lockMutation();
        capture.nestedMutationAllowed = capture.nestedTracker->mutationAllowed(mutation);
    }
    if (capture.copyArrays && call.count <= MaximumIntegratedBuffers) {
        for (std::uint32_t index = 0; index < call.count; ++index) {
            capture.copiedDirect[index] = call.direct[index];
            capture.copiedBytes[index] = call.directBytes[index];
            if (call.compute) capture.copiedCompute[index] = call.compute[index];
            if (call.computeBytes) capture.copiedComputeBytes[index] = call.computeBytes[index];
        }
    }
    return capture.result;
}

std::int32_t blockingOriginalCall(void* opaque, const GnmSubmitCall&) {
    auto& blocking = *static_cast<BlockingOriginal*>(opaque);
    blocking.calls.fetch_add(1u, std::memory_order_relaxed);
    blocking.entered.set_value();
    blocking.release.wait();
    return 0;
}

bool allowAttempt(void*, const GnmPresenterResources&, const GnmPreparedPresent&) { return true; }

bool protectedRead(void* opaque, const void* source, void* destination, std::size_t bytes) {
    auto& context = *static_cast<ReadContext*>(opaque);
    ++context.calls;
    if (source == context.failSource) return false;
    std::memcpy(destination, source, bytes);
    if (source == context.tornSource && ++context.tornReads == 2u && bytes >= 2u * sizeof(std::uint32_t)) static_cast<std::uint32_t*>(destination)[1] ^= 1u;
    return true;
}

bool readableCommand(void* opaque, const void* source, std::size_t bytes) {
    auto& context = *static_cast<ReadContext*>(opaque);
    ++context.readableCalls;
    const std::uintptr_t start = reinterpret_cast<std::uintptr_t>(source);
    return !context.deniedEnd || start >= context.deniedEnd || context.deniedStart >= start + bytes;
}

bool publishWrites(void* opaque, const GnmMemoryView* views, std::size_t count) {
    auto& context = *static_cast<PublishContext*>(opaque);
    assert(views && count == 5u && views[0].cpuAddress && views[4].cpuAddress);
    ++context.calls;
    if (context.invalidate) context.registrations->observeUnregister(0, 3, 0);
    return !context.fail;
}

bool markAttempted(void* opaque, const GnmPresenterResources& resources, const GnmPreparedPresent& prepared) {
    auto& context = *static_cast<AttemptContext*>(opaque);
    assert(resources.pixels && resources.shader && resources.table && resources.fence && resources.commands);
    assert(prepared.completionIdentity.ticket.sequence && prepared.completionIdentity.flipArg == 42u && prepared.completionIdentity.frameSequence);
    ++context.calls;
    context.originalCallsAtMark = context.original->calls;
    return context.allow;
}

bool armTerminal(void* opaque, GnmCompletionBinding& binding) {
    auto& capture = *static_cast<TerminalCapture*>(opaque);
    ++capture.arms;
    if (!capture.allowArm) return false;
    assert(binding.identity.ticket.sequence && binding.identity.packet.count && binding.terminalFenceAddress && binding.terminalToken);
    binding.preSubmitFenceValue = binding.terminalToken - 1u;
    if (capture.mutateToken) ++binding.terminalToken;
    if (capture.invalidateOnArm) capture.registrations->observeUnregister(0, 3, 0);
    return true;
}

bool cancelTerminal(void* opaque) {
    auto& capture = *static_cast<TerminalCapture*>(opaque);
    ++capture.cancels;
    return capture.allowCancel;
}

bool markTerminal(void* opaque) {
    auto& capture = *static_cast<TerminalCapture*>(opaque);
    ++capture.marks;
    capture.originalCallsAtMark = capture.original->calls;
    return capture.allowMark;
}

bool returnTerminal(void* opaque, bool accepted) {
    auto& capture = *static_cast<TerminalCapture*>(opaque);
    ++capture.returns;
    capture.originalCallsAtReturn = capture.original->calls;
    capture.originalAccepted = accepted;
    return true;
}

std::int32_t mapFlexible(void*, void** output, std::size_t bytes, std::uint32_t, std::uint32_t) {
    *output = std::aligned_alloc(GnmMemoryPageBytes, bytes);
    return *output ? 0 : -1;
}

bool verifyGpuMapping(void*, void* address, std::size_t bytes, std::uint32_t protection) { return address && bytes >= GnmMemoryPageBytes && protection == GnmCpuGpuReadWrite; }
std::int32_t unmap(void*, void* address, std::size_t) { std::free(address); return 0; }

std::vector<std::uint8_t> raster(std::uint64_t sequence) {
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
    header.sequence = sequence;
    std::vector<std::uint8_t> frame(header.totalBytes);
    std::memcpy(frame.data(), &header, sizeof(header));
    for (std::size_t index = sizeof(header); index < frame.size(); ++index) frame[index] = static_cast<std::uint8_t>(index);
    return frame;
}

VideoOutRegistrationObservation registration() {
    VideoOutRegistrationObservation observation{};
    observation.handle = 3;
    observation.count = 3;
    observation.attributes = {static_cast<std::int32_t>(SdrTenBitVideoOutFormat), 0, 0, 1920u, 1080u, 1920u, {0u, 0u}};
    observation.gpuMode = GpuMode::Base;
    for (std::uint32_t index = 0; index < 3u; ++index) observation.buffers[index] = {0x20c0000000ull + static_cast<std::uint64_t>(index) * 0x1000000ull, 0x800000ull};
    return observation;
}

}

int main() {
    FrameMailbox mailbox;
    assert(mailbox.open({1920u, 1080u}));
    const auto frame = raster(1u);
    assert(mailbox.publish(frame.data(), frame.size()));
    VideoOutRegistrationTracker registrations;
    assert(registrations.observeRegister(registration()));
    GnmFramePresenter presenter(mailbox, 2u, 9u);
    GnmMemoryOps memoryOps{};
    memoryOps.mapFlexible = mapFlexible;
    memoryOps.verifyGpuMapping = verifyGpuMapping;
    memoryOps.unmap = unmap;
    GnmMemoryLease pixels(memoryOps);
    GnmMemoryLease shader(memoryOps);
    GnmMemoryLease table(memoryOps);
    GnmMemoryLease fence(memoryOps);
    GnmMemoryLease commands(memoryOps);
    assert(pixels.acquire({GnmMemoryKind::Flexible, 4096u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(shader.acquire({GnmMemoryKind::Flexible, 512u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(table.acquire({GnmMemoryKind::Flexible, sizeof(GnmShaderTable), GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(fence.acquire({GnmMemoryKind::Flexible, 16u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(commands.acquire({GnmMemoryKind::Flexible, 4096u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);

    std::array<std::uint32_t, 96> lastDcb{};
    lastDcb[32] = 0xC03E1000u;
    lastDcb[33] = 0x68750777u;
    std::array<void*, 2> direct{{reinterpret_cast<void*>(0x100000u), lastDcb.data()}};
    std::array<std::uint32_t, 2> directBytes{{256u, sizeof(lastDcb)}};
    std::array<std::uint32_t, 128> shaderWords{};
    shaderWords[0] = 0x8F058804u;
    OriginalCapture original{};
    ReadContext reads{};
    PublishContext publish{&registrations};
    AttemptContext attempt{&original};
    GnmSubmitReentryGuard guard;
    GnmSubmitAdapterRequest request{};
    request.call = {2u, direct.data(), directBytes.data(), nullptr, nullptr, 3u, 1u, 1u, 42};
    request.original = {&original, originalCall};
    request.attempt = {&attempt, markAttempted};
    request.reentry = &guard;
    request.reads = {&reads, protectedRead, readableCommand};
    request.registrations = &registrations;
    request.presenter = &presenter;
    request.resources = {&pixels, &shader, &table, &fence, &commands};
    request.writes = {&publish, publishWrites};
    request.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    request.completedGpuSerialVerified = true;
    GnmSubmitAdapterDiagnostic diagnostic{};
    request.diagnostic = &diagnostic;

    const GnmSubmitOriginal savedOriginal = request.original;
    request.original = {};
    const auto missing = submitIntegratedGnm(request);
    assert(missing.path == GnmSubmitAdapterPath::MissingOriginal && missing.originalResult == -1 && original.calls == 0u && diagnostic.stage == GnmSubmitAdapterStage::MissingOriginal);
    request.original = savedOriginal;
    request.reentry = nullptr;
    const auto noGuard = submitIntegratedGnm(request);
    assert(noGuard.path == GnmSubmitAdapterPath::PassThrough && original.calls == 1u && original.direct == direct.data() && presenter.allRetired() && diagnostic.stage == GnmSubmitAdapterStage::ReentryGuard);
    request.reentry = &guard;
    guard.entered.test_and_set(std::memory_order_acquire);
    const auto reentered = submitIntegratedGnm(request);
    assert(reentered.path == GnmSubmitAdapterPath::PassThrough && original.calls == 2u && presenter.allRetired());
    guard.entered.clear(std::memory_order_release);

    request.call.count = 9u;
    const std::uint32_t readsBeforeInvalid = reads.calls;
    const auto badCount = submitIntegratedGnm(request);
    assert(badCount.path == GnmSubmitAdapterPath::PassThrough && original.calls == 3u && reads.calls == readsBeforeInvalid && presenter.allRetired() && diagnostic.stage == GnmSubmitAdapterStage::InvalidCall);
    request.call.count = 2u;
    reads.failSource = direct.data();
    const auto unreadable = submitIntegratedGnm(request);
    assert(unreadable.path == GnmSubmitAdapterPath::PassThrough && original.calls == 4u && original.direct == direct.data() && presenter.allRetired() && diagnostic.stage == GnmSubmitAdapterStage::DirectArrayRead);
    reads.failSource = lastDcb.data();
    const auto unreadableTail = submitIntegratedGnm(request);
    assert(unreadableTail.path == GnmSubmitAdapterPath::PassThrough && original.calls == 5u && presenter.allRetired() && diagnostic.stage == GnmSubmitAdapterStage::SuffixRead);
    reads.failSource = nullptr;

    OriginalCapture diagnosticOriginal{};
    GnmFramePresenter diagnosticPresenter(mailbox, 2u, 12u);
    request.original = {&diagnosticOriginal, originalCall};
    request.presenter = &diagnosticPresenter;
    request.slot = 2u;
    const auto rejectedSlot = submitIntegratedGnm(request);
    assert(rejectedSlot.path == GnmSubmitAdapterPath::PassThrough && diagnosticOriginal.calls == 1u && diagnostic.stage == GnmSubmitAdapterStage::PresenterRejected && diagnostic.presenterError == GnmFramePresentError::SlotUnavailable && diagnostic.slotError == static_cast<std::uint8_t>(GnmSlotError::InvalidSlot) && diagnostic.compositorError == static_cast<std::uint8_t>(PlanError::None));
    request.slot = 0u;
    VideoOutRegistrationTracker neoRegistrations;
    VideoOutRegistrationObservation neoObservation = registration();
    neoObservation.gpuMode = GpuMode::Neo;
    assert(neoRegistrations.observeRegister(neoObservation));
    request.registrations = &neoRegistrations;
    const auto rejectedSurface = submitIntegratedGnm(request);
    assert(rejectedSurface.path == GnmSubmitAdapterPath::PassThrough && diagnosticOriginal.calls == 2u && diagnostic.stage == GnmSubmitAdapterStage::PresenterRejected && diagnostic.presenterError == GnmFramePresentError::FramePlanRejected && diagnostic.frameError == FramePlanHandoffError::PlanRejected && diagnostic.compositorError == static_cast<std::uint8_t>(PlanError::UnsupportedSurface) && diagnostic.slotError == static_cast<std::uint8_t>(GnmSlotError::None) && diagnosticPresenter.allRetired());
    request.original = savedOriginal;
    request.registrations = &registrations;
    request.presenter = &presenter;

    GnmFramePresenter rewrittenPresenter(mailbox, 2u, 10u);
    request.presenter = &rewrittenPresenter;
    request.terminalFence = {0x3000000000ull, 0x12345678u};
    TerminalCapture terminal{&original, &registrations};
    request.terminalOps = {&terminal, armTerminal, cancelTerminal, markTerminal, returnTerminal};
    original.copyArrays = true;
    original.nestedTracker = &registrations;
    const auto rewritten = submitIntegratedGnm(request);
    assert(rewritten.path == GnmSubmitAdapterPath::Rewritten && rewritten.holdsTicket && rewritten.originalResult == 0 && original.calls == 6u && diagnostic.stage == GnmSubmitAdapterStage::Rewritten && diagnostic.presenterError == GnmFramePresentError::None);
    assert(!original.nestedMutationAllowed);
    {
        auto mutation = registrations.lockMutation();
        assert(registrations.mutationAllowed(mutation));
    }
    assert(rewritten.prepared.completionIdentity.flipArg == 42u && rewritten.prepared.completionIdentity.surface.address == registration().buffers[1].address);
    assert(rewritten.prepared.terminalFence.address == request.terminalFence.address && rewritten.prepared.terminalFence.token == request.terminalFence.token && static_cast<std::uint32_t*>(commands.view().cpuAddress)[90] == 0x68750781u && lastDcb[33] == 0x68750777u);
    assert(attempt.calls == 1u && attempt.originalCallsAtMark == 5u);
    assert(terminal.arms == 1u && terminal.cancels == 0u && terminal.marks == 1u && terminal.returns == 1u && terminal.originalCallsAtMark == 5u && terminal.originalCallsAtReturn == 6u && terminal.originalAccepted);
    assert(original.count == 3u && original.direct != direct.data() && original.copiedDirect[0] == direct[0] && original.copiedDirect[1] == direct[1] && original.copiedDirect[2] == commands.view().cpuAddress);
    assert(original.copiedBytes[1] == 128u && original.copiedBytes[2] == rewritten.prepared.packet.overlayWordCount * 4u);
    assert(!rewrittenPresenter.allRetired() && !rewrittenPresenter.cancelUnsubmitted(rewritten.prepared));
    assert(!rewrittenPresenter.retire(rewritten.prepared, 0u));
    assert(!rewrittenPresenter.retire(rewritten.prepared, rewritten.prepared.ticket.completionValue()) && !rewrittenPresenter.allRetired());

    GnmFramePresenter failedPresenter(mailbox, 2u, 11u);
    request.terminalFence = {};
    request.terminalOps = {};
    request.presenter = &failedPresenter;
    original.result = -17;
    const auto failedOriginal = submitIntegratedGnm(request);
    assert(failedOriginal.path == GnmSubmitAdapterPath::Rewritten && failedOriginal.originalResult == -17 && failedOriginal.holdsTicket && original.calls == 7u && !failedPresenter.allRetired());
    assert(attempt.calls == 2u && attempt.originalCallsAtMark == 6u);
    assert(!failedPresenter.retire(failedOriginal.prepared, failedOriginal.prepared.ticket.completionValue()) && !failedPresenter.allRetired());
    original.result = 0;
    original.copyArrays = false;
    request.presenter = &presenter;

    publish.invalidate = true;
    const auto staleRegistration = submitIntegratedGnm(request);
    assert(staleRegistration.path == GnmSubmitAdapterPath::PassThrough && original.calls == 8u && original.direct == direct.data() && presenter.allRetired());
    publish.invalidate = false;
    assert(registrations.observeRegister(registration()));
    publish.fail = true;
    const auto failedPublish = submitIntegratedGnm(request);
    assert(failedPublish.path == GnmSubmitAdapterPath::PassThrough && original.calls == 9u && presenter.allRetired());
    publish.fail = false;
    request.completedGpuSerialVerified = false;
    const auto noCompletionProof = submitIntegratedGnm(request);
    assert(noCompletionProof.path == GnmSubmitAdapterPath::PassThrough && original.calls == 10u && presenter.allRetired());

    request.completedGpuSerialVerified = true;
    request.reads.readable = nullptr;
    const auto noMappingProof = submitIntegratedGnm(request);
    assert(noMappingProof.path == GnmSubmitAdapterPath::PassThrough && original.calls == 11u && presenter.allRetired());
    request.reads.readable = readableCommand;
    reads.deniedStart = 0x100080u;
    reads.deniedEnd = 0x1000c0u;
    const auto middleGap = submitIntegratedGnm(request);
    assert(middleGap.path == GnmSubmitAdapterPath::PassThrough && original.calls == 12u && original.direct == direct.data() && presenter.allRetired());
    reads.deniedStart = reinterpret_cast<std::uintptr_t>(lastDcb.data()) + 64u;
    reads.deniedEnd = reads.deniedStart + 64u;
    const auto tailGap = submitIntegratedGnm(request);
    assert(tailGap.path == GnmSubmitAdapterPath::PassThrough && original.calls == 13u && presenter.allRetired());
    reads.deniedStart = 0u;
    reads.deniedEnd = 0u;
    request.call.compute = direct.data();
    request.call.computeBytes = nullptr;
    const auto mismatchedCompute = submitIntegratedGnm(request);
    assert(mismatchedCompute.path == GnmSubmitAdapterPath::PassThrough && original.calls == 14u && presenter.allRetired());
    request.call.compute = nullptr;
    directBytes[0] = 0u;
    const auto zeroDirect = submitIntegratedGnm(request);
    assert(zeroDirect.path == GnmSubmitAdapterPath::PassThrough && original.calls == 15u && presenter.allRetired());
    directBytes[0] = 256u;
    std::array<void*, 2> compute{{reinterpret_cast<void*>(0x300000u), nullptr}};
    std::array<std::uint32_t, 2> computeBytes{{64u, 0u}};
    request.call.compute = compute.data();
    request.call.computeBytes = computeBytes.data();
    reads.deniedStart = 0x300010u;
    reads.deniedEnd = 0x300020u;
    const auto computeGap = submitIntegratedGnm(request);
    assert(computeGap.path == GnmSubmitAdapterPath::PassThrough && original.calls == 16u && original.compute == compute.data() && presenter.allRetired());
    reads.deniedStart = 0u;
    reads.deniedEnd = 0u;
    GnmFramePresenter computePresenter(mailbox, 2u, 12u);
    request.presenter = &computePresenter;
    original.copyArrays = true;
    const auto rewrittenCompute = submitIntegratedGnm(request);
    assert(rewrittenCompute.path == GnmSubmitAdapterPath::Rewritten && rewrittenCompute.holdsTicket && original.calls == 17u && original.compute != compute.data());
    assert(attempt.calls == 3u && attempt.originalCallsAtMark == 16u);
    assert(original.copiedCompute[0] == compute[0] && original.copiedComputeBytes[0] == computeBytes[0] && original.copiedCompute[2] == nullptr && original.copiedComputeBytes[2] == 0u);
    assert(!computePresenter.retire(rewrittenCompute.prepared, rewrittenCompute.prepared.ticket.completionValue()) && !computePresenter.allRetired());
    original.copyArrays = false;
    request.presenter = &presenter;
    reads.failSource = computeBytes.data();
    const auto unreadableComputeArray = submitIntegratedGnm(request);
    assert(unreadableComputeArray.path == GnmSubmitAdapterPath::PassThrough && original.calls == 18u && original.computeBytes == computeBytes.data() && presenter.allRetired());
    reads.failSource = nullptr;
    request.call.directBytes = nullptr;
    const auto missingDirectArray = submitIntegratedGnm(request);
    assert(missingDirectArray.path == GnmSubmitAdapterPath::PassThrough && original.calls == 19u && original.directBytes == nullptr && presenter.allRetired());

    request.call.directBytes = directBytes.data();
    GnmFramePresenter missingAttemptPresenter(mailbox, 2u, 13u);
    request.presenter = &missingAttemptPresenter;
    request.attempt = {};
    const auto missingAttempt = submitIntegratedGnm(request);
    assert(missingAttempt.path == GnmSubmitAdapterPath::PassThrough && original.calls == 20u && missingAttemptPresenter.allRetired() && attempt.calls == 3u);

    GnmFramePresenter refusedAttemptPresenter(mailbox, 2u, 14u);
    request.presenter = &refusedAttemptPresenter;
    request.attempt = {&attempt, markAttempted};
    attempt.allow = false;
    const auto refusedAttempt = submitIntegratedGnm(request);
    assert(refusedAttempt.path == GnmSubmitAdapterPath::PassThroughWithRetainedTicket && refusedAttempt.holdsTicket && original.calls == 21u);
    assert(attempt.calls == 4u && attempt.originalCallsAtMark == 20u && original.direct == direct.data() && !refusedAttemptPresenter.allRetired());

    VideoOutRegistrationTracker leasedRegistrations;
    assert(leasedRegistrations.observeRegister(registration()));
    GnmFramePresenter leasedPresenter(mailbox, 1u, 16u);
    BlockingOriginal blocked{};
    std::promise<void> releaseOriginal;
    blocked.release = releaseOriginal.get_future();
    auto enteredOriginal = blocked.entered.get_future();
    request.registrations = &leasedRegistrations;
    request.presenter = &leasedPresenter;
    request.original = {&blocked, blockingOriginalCall};
    request.attempt = {nullptr, allowAttempt};
    std::promise<GnmSubmitAdapterResult> submitPromise;
    auto submitted = submitPromise.get_future();
    std::thread submitThread([&]() { submitPromise.set_value(submitIntegratedGnm(request)); });
    enteredOriginal.wait();
    RegisteredSurface leasedSurface{};
    assert(leasedRegistrations.trySnapshot(3u, 1u, leasedSurface));
    std::promise<void> closeStarted;
    std::promise<void> closeFinished;
    auto startedClose = closeStarted.get_future();
    auto finishedClose = closeFinished.get_future();
    std::thread closeThread([&]() {
        closeStarted.set_value();
        auto lifetime = leasedRegistrations.lockMutation();
        leasedRegistrations.observeClose(0, 3);
        closeFinished.set_value();
    });
    startedClose.wait();
    assert(finishedClose.wait_for(std::chrono::milliseconds(50)) == std::future_status::timeout && leasedRegistrations.stillCurrent(leasedSurface));
    releaseOriginal.set_value();
    submitThread.join();
    closeThread.join();
    assert(submitted.get().path == GnmSubmitAdapterPath::Rewritten && blocked.calls.load(std::memory_order_relaxed) == 1u && finishedClose.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready && !leasedRegistrations.trySnapshot(3u, 1u, leasedSurface));

    VideoOutRegistrationTracker busyRegistrations;
    assert(busyRegistrations.observeRegister(registration()));
    std::promise<void> mutationEntered;
    std::promise<void> releaseMutation;
    auto mutationHeld = mutationEntered.get_future();
    auto mutationReleased = releaseMutation.get_future();
    std::thread mutating([&]() {
        auto lifetime = busyRegistrations.lockMutation();
        mutationEntered.set_value();
        mutationReleased.wait();
    });
    mutationHeld.wait();
    OriginalCapture busyOriginal{};
    request.registrations = &busyRegistrations;
    request.original = {&busyOriginal, originalCall};
    const auto busyResult = submitIntegratedGnm(request);
    assert(busyResult.path == GnmSubmitAdapterPath::PassThrough && busyOriginal.calls == 1u && busyOriginal.direct == direct.data());
    releaseMutation.set_value();
    mutating.join();

    OriginalCapture terminalOriginal{};
    AttemptContext terminalAttempt{&terminalOriginal};
    TerminalCapture terminalCapture{&terminalOriginal, &registrations};
    GnmSubmitAdapterRequest terminalRequest = request;
    terminalRequest.call.compute = nullptr;
    terminalRequest.call.computeBytes = nullptr;
    terminalRequest.original = {&terminalOriginal, originalCall};
    terminalRequest.attempt = {&terminalAttempt, markAttempted};
    terminalRequest.registrations = &registrations;
    terminalRequest.terminalFence = {0x3000000000ull, 0x12345679u};
    terminalRequest.terminalOps = {&terminalCapture, armTerminal, cancelTerminal, markTerminal, returnTerminal};
    GnmFramePresenter missingTerminalOpsPresenter(mailbox, 1u, 17u);
    terminalRequest.presenter = &missingTerminalOpsPresenter;
    terminalRequest.terminalOps = {};
    const auto missingTerminalOps = submitIntegratedGnm(terminalRequest);
    assert(missingTerminalOps.path == GnmSubmitAdapterPath::PassThrough && !missingTerminalOps.holdsTicket && terminalOriginal.calls == 1u && terminalOriginal.direct == direct.data() && missingTerminalOpsPresenter.allRetired());
    terminalRequest.terminalOps = {&terminalCapture, armTerminal, cancelTerminal, markTerminal, returnTerminal};

    GnmFramePresenter rejectedArmPresenter(mailbox, 1u, 18u);
    terminalRequest.presenter = &rejectedArmPresenter;
    terminalCapture.allowArm = false;
    const auto rejectedArm = submitIntegratedGnm(terminalRequest);
    assert(rejectedArm.path == GnmSubmitAdapterPath::PassThrough && !rejectedArm.holdsTicket && terminalOriginal.calls == 2u && terminalCapture.arms == 1u && !terminalCapture.cancels && !terminalCapture.marks && rejectedArmPresenter.allRetired());
    terminalCapture.allowArm = true;

    GnmFramePresenter changedBindingPresenter(mailbox, 1u, 19u);
    terminalRequest.presenter = &changedBindingPresenter;
    terminalCapture.mutateToken = true;
    const auto changedBinding = submitIntegratedGnm(terminalRequest);
    assert(changedBinding.path == GnmSubmitAdapterPath::PassThrough && !changedBinding.holdsTicket && terminalOriginal.calls == 3u && terminalCapture.cancels == 1u && !terminalCapture.marks && changedBindingPresenter.allRetired());
    terminalCapture.mutateToken = false;

    GnmFramePresenter staleAfterArmPresenter(mailbox, 1u, 20u);
    terminalRequest.presenter = &staleAfterArmPresenter;
    terminalCapture.invalidateOnArm = true;
    const auto staleAfterArm = submitIntegratedGnm(terminalRequest);
    assert(staleAfterArm.path == GnmSubmitAdapterPath::PassThrough && !staleAfterArm.holdsTicket && terminalOriginal.calls == 4u && terminalCapture.cancels == 2u && !terminalCapture.marks && staleAfterArmPresenter.allRetired());
    terminalCapture.invalidateOnArm = false;
    assert(registrations.observeRegister(registration()));

    GnmFramePresenter refusedTerminalMarkPresenter(mailbox, 1u, 21u);
    terminalRequest.presenter = &refusedTerminalMarkPresenter;
    terminalCapture.allowMark = false;
    const auto refusedTerminalMark = submitIntegratedGnm(terminalRequest);
    assert(refusedTerminalMark.path == GnmSubmitAdapterPath::PassThroughWithRetainedTicket && refusedTerminalMark.holdsTicket && terminalOriginal.calls == 5u && terminalOriginal.direct == direct.data() && terminalCapture.marks == 1u && terminalCapture.cancels == 2u && !terminalCapture.returns && !terminalAttempt.calls && !refusedTerminalMarkPresenter.allRetired());
    terminalCapture.allowMark = true;

    GnmFramePresenter refusedTerminalOwnerPresenter(mailbox, 1u, 22u);
    terminalRequest.presenter = &refusedTerminalOwnerPresenter;
    terminalAttempt.allow = false;
    const auto refusedTerminalOwner = submitIntegratedGnm(terminalRequest);
    assert(refusedTerminalOwner.path == GnmSubmitAdapterPath::PassThroughWithRetainedTicket && refusedTerminalOwner.holdsTicket && terminalOriginal.calls == 6u && terminalOriginal.direct == direct.data() && terminalCapture.marks == 2u && terminalCapture.cancels == 2u && !terminalCapture.returns && terminalAttempt.calls == 1u && !refusedTerminalOwnerPresenter.allRetired());
    terminalAttempt.allow = true;

    GnmFramePresenter failedTerminalOriginalPresenter(mailbox, 1u, 23u);
    terminalRequest.presenter = &failedTerminalOriginalPresenter;
    terminalOriginal.result = -19;
    const auto failedTerminalOriginal = submitIntegratedGnm(terminalRequest);
    assert(failedTerminalOriginal.path == GnmSubmitAdapterPath::Rewritten && failedTerminalOriginal.holdsTicket && failedTerminalOriginal.originalResult == -19 && terminalOriginal.calls == 7u && terminalCapture.marks == 3u && terminalCapture.returns == 1u && terminalCapture.originalCallsAtReturn == 7u && !terminalCapture.originalAccepted && !failedTerminalOriginalPresenter.allRetired());

    GnmFramePresenter refusedTerminalCancelPresenter(mailbox, 1u, 24u);
    terminalRequest.presenter = &refusedTerminalCancelPresenter;
    terminalCapture.mutateToken = true;
    terminalCapture.allowCancel = false;
    terminalOriginal.result = 0;
    const auto refusedTerminalCancel = submitIntegratedGnm(terminalRequest);
    assert(refusedTerminalCancel.path == GnmSubmitAdapterPath::PassThroughWithRetainedTicket && refusedTerminalCancel.holdsTicket && terminalOriginal.calls == 8u && terminalOriginal.direct == direct.data() && terminalCapture.cancels == 3u && terminalCapture.marks == 3u && terminalCapture.returns == 1u && !refusedTerminalCancelPresenter.allRetired());

    // The fake original captures arguments but never submits GPU work; only that makes fixture cleanup safe.
    assert(pixels.release(true) == GnmMemoryError::None);
    assert(shader.release(true) == GnmMemoryError::None);
    assert(table.release(true) == GnmMemoryError::None);
    assert(fence.release(true) == GnmMemoryError::None);
    assert(commands.release(true) == GnmMemoryError::None);

    DirectPool directPool;
    GnmResourceOwner owned(directPool.memoryOps(), directPool.publishOps());
    assert(owned.acquire({4096u, 512u, sizeof(GnmShaderTable), 4096u}) == GnmMemoryError::None);
    VideoOutRegistrationTracker ownedRegistrations;
    assert(ownedRegistrations.observeRegister(registration()));
    GnmFramePresenter ownedPresenter(mailbox, 1u, 15u);
    OriginalCapture ownedOriginal{};
    GnmSubmitReentryGuard ownedGuard;
    GnmSubmitAdapterRequest ownedRequest{};
    ownedRequest.call = {2u, direct.data(), directBytes.data(), nullptr, nullptr, 3u, 1u, 1u, 42};
    ownedRequest.original = {&ownedOriginal, originalCall};
    ownedRequest.attempt = owned.attemptOps();
    ownedRequest.reentry = &ownedGuard;
    ownedRequest.reads = {&reads, protectedRead, readableCommand};
    ownedRequest.registrations = &ownedRegistrations;
    ownedRequest.presenter = &ownedPresenter;
    ownedRequest.resources = owned.resources();
    ownedRequest.writes = owned.writeOps();
    ownedRequest.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    ownedRequest.completedGpuSerialVerified = true;
    const auto ownedResult = submitIntegratedGnm(ownedRequest);
    assert(ownedResult.path == GnmSubmitAdapterPath::Rewritten && ownedResult.holdsTicket && ownedOriginal.calls == 1u && directPool.flushes == 1u);
    assert(owned.submitted() && !owned.ready() && owned.releaseUnsubmitted() == GnmMemoryError::GpuWorkPending);
    assert(!ownedPresenter.retire(ownedResult.prepared, ownedResult.prepared.ticket.completionValue()));

    DirectPool oneShotPool;
    GnmResourceOwner oneShotOwner(oneShotPool.memoryOps(), oneShotPool.publishOps());
    assert(oneShotOwner.acquire({4096u, 512u, sizeof(GnmShaderTable), 4096u}) == GnmMemoryError::None);
    VideoOutRegistrationTracker oneShotRegistrations;
    assert(oneShotRegistrations.observeRegister(registration()));
    GnmFramePresenter oneShotPresenter(mailbox, 1u, 16u);
    std::array<std::uint32_t, 96> oneShotDcb{};
    oneShotDcb[32] = 0xC03E1000u;
    oneShotDcb[33] = 0x68750781u;
    oneShotDcb[34] = 0x500003u;
    oneShotDcb[35] = 0u;
    oneShotDcb[36] = 0x9AC34211u;
    oneShotDcb[37] = 0x28u;
    oneShotDcb[38] = 0u;
    std::array<void*, 1> oneShotDirect{{oneShotDcb.data()}};
    std::array<std::uint32_t, 1> oneShotBytes{{sizeof(oneShotDcb)}};
    OriginalCapture oneShotOriginal{};
    oneShotOriginal.copyArrays = true;
    ReadContext oneShotReads{};
    oneShotReads.tornSource = oneShotDcb.data();
    GnmSubmitReentryGuard oneShotGuard;
    GnmSubmitAdapterRequest oneShotRequest{};
    oneShotRequest.call = {1u, oneShotDirect.data(), oneShotBytes.data(), nullptr, nullptr, 3u, 1u, 1u, 42};
    oneShotRequest.original = {&oneShotOriginal, originalCall};
    oneShotRequest.attempt = oneShotOwner.attemptOps();
    oneShotRequest.reentry = &oneShotGuard;
    oneShotRequest.reads = {&oneShotReads, protectedRead, readableCommand};
    oneShotRequest.registrations = &oneShotRegistrations;
    oneShotRequest.presenter = &oneShotPresenter;
    oneShotRequest.resources = oneShotOwner.resources();
    oneShotRequest.writes = oneShotOwner.writeOps();
    oneShotRequest.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    oneShotRequest.requireExistingTerminalTail = true;
    GnmSubmitAdapterDiagnostic oneShotDiagnostic{};
    oneShotRequest.diagnostic = &oneShotDiagnostic;
    const auto tornOneShot = submitIntegratedGnm(oneShotRequest);
    assert(tornOneShot.path == GnmSubmitAdapterPath::PassThrough && !tornOneShot.holdsTicket && oneShotReads.tornReads == 2u && oneShotOriginal.calls == 1u && oneShotOriginal.direct == oneShotDirect.data() && oneShotPool.flushes == 0u && oneShotPresenter.firstUseEligible() && oneShotOwner.firstUseEligible() && oneShotDiagnostic.stage == GnmSubmitAdapterStage::ExistingTailUnstable);
    oneShotReads.tornSource = nullptr;
    const auto validOneShot = submitIntegratedGnm(oneShotRequest);
    assert(validOneShot.path == GnmSubmitAdapterPath::Rewritten && validOneShot.holdsTicket && oneShotOriginal.calls == 2u && oneShotOriginal.count == 2u && oneShotPool.flushes == 1u && oneShotOwner.submitted() && !oneShotPresenter.firstUseEligible() && oneShotDiagnostic.stage == GnmSubmitAdapterStage::Rewritten && oneShotDiagnostic.tailError == GnmExistingTerminalError::None);
    assert(oneShotOriginal.copiedBytes[0] == 32u * sizeof(std::uint32_t) && oneShotOriginal.copiedDirect[1] == oneShotPool.mapped[4] && static_cast<std::uint32_t*>(oneShotOriginal.copiedDirect[1])[validOneShot.prepared.packet.overlayWordCount - 64u + 1u] == 0x68750781u && oneShotDcb[33] == 0x68750781u);
}
