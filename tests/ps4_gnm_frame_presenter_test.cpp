#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"
#include "platform/ps4/game/EarlyColorProbe.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>
#include <type_traits>
#include <vector>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct FakeContext { FrameMailbox* mailbox{}; bool failPublish{}; bool closeOnPublish{}; const std::vector<std::uint8_t>* replacementOnPublish{}; std::uint64_t clock{}; std::uint32_t publishCount{}; };

struct BlockingPublish {
    FakeContext* base{};
    std::mutex mutex;
    std::condition_variable changed;
    bool entered{};
    bool released{};
};

std::int32_t mapFlexible(void*, void** output, std::size_t bytes, std::uint32_t, std::uint32_t) {
    *output = std::aligned_alloc(GnmMemoryPageBytes, bytes);
    return *output ? 0 : -1;
}

bool verifyGpuMapping(void*, void* address, std::size_t bytes, std::uint32_t protection) { return address && bytes >= GnmMemoryPageBytes && protection == GnmCpuGpuReadWrite; }

std::int32_t unmap(void*, void* address, std::size_t) { std::free(address); return 0; }

bool publishWrites(void* opaque, const GnmMemoryView* views, std::size_t count) {
    auto& context = *static_cast<FakeContext*>(opaque);
    assert(views && count == 5u && views[0].cpuAddress && views[4].cpuAddress);
    ++context.publishCount;
    if (context.closeOnPublish) context.mailbox->close();
    if (context.replacementOnPublish) {
        const auto* replacement = context.replacementOnPublish;
        context.replacementOnPublish = nullptr;
        assert(context.mailbox->publish(replacement->data(), replacement->size()));
    }
    return !context.failPublish;
}

bool publishWritesAfterRelease(void* opaque, const GnmMemoryView* views, std::size_t count) {
    auto& blocking = *static_cast<BlockingPublish*>(opaque);
    {
        std::unique_lock<std::mutex> lock(blocking.mutex);
        blocking.entered = true;
        blocking.changed.notify_all();
        blocking.changed.wait(lock, [&]() { return blocking.released; });
    }
    return publishWrites(blocking.base, views, count);
}

std::uint64_t nowNs(void* opaque) {
    auto& context = *static_cast<FakeContext*>(opaque);
    context.clock += 100u;
    return context.clock;
}

std::vector<std::uint8_t> raster(std::uint64_t sequence) {
    WinshippingPs4RasterHeader header{};
    header.sequence = sequence;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = 1920u;
    header.viewportHeight = 1080u;
    header.contentX = 10u;
    header.contentY = 20u;
    header.contentWidth = 8u;
    header.contentHeight = 8u;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = 32u;
    header.pixelBytes = 256u;
    header.totalBytes = sizeof(header) + header.pixelBytes;
    std::vector<std::uint8_t> bytes(header.totalBytes);
    std::memcpy(bytes.data(), &header, sizeof(header));
    for (std::size_t index = sizeof(header); index < bytes.size(); ++index) bytes[index] = static_cast<std::uint8_t>(index);
    return bytes;
}

void placeTail(std::uint32_t* words) {
    words[32] = 0xC03E1000u;
    words[33] = 0x68750777u;
}

std::array<std::uint32_t, 64> terminalBefore(std::uint64_t address, std::uint32_t token) {
    std::array<std::uint32_t, 64> words{};
    words[0] = 0xC03E1000u;
    words[1] = 0x68750781u;
    words[2] = static_cast<std::uint32_t>(address);
    words[3] = static_cast<std::uint32_t>(address >> 32);
    words[4] = token;
    words[5] = 0x28u;
    words[58] = 0xC0044700u;
    return words;
}

std::array<std::uint32_t, 64> terminalAfter(const std::array<std::uint32_t, 64>& before) {
    auto words = before;
    words[0] = 0xC0033700u;
    words[1] = 0x500u;
    words[2] = 0x120000u;
    words[3] = 0u;
    words[4] = 1u;
    words[5] = 0xC0331000u;
    words[6] = 0x68750776u;
    words[59] = 0x500u | (before[5] & 0x3fu) | ((before[6] & 0x3fu) << 12);
    words[60] = before[2] & ~3u;
    words[61] = 0x22000000u | (before[3] & 0xffffu);
    words[62] = before[4];
    words[63] = 0u;
    return words;
}

}

int main() {
    FrameMailbox mailbox;
    assert(mailbox.open({1920u, 1080u}));
    const std::vector<std::uint8_t> firstRaster = raster(1u);
    assert(mailbox.publish(firstRaster.data(), firstRaster.size()));

    FakeContext context{&mailbox};
    GnmMemoryOps memoryOps{};
    memoryOps.context = &context;
    memoryOps.mapFlexible = mapFlexible;
    memoryOps.verifyGpuMapping = verifyGpuMapping;
    memoryOps.unmap = unmap;
    GnmMemoryLease pixels(memoryOps);
    GnmMemoryLease shader(memoryOps);
    GnmMemoryLease table(memoryOps);
    GnmMemoryLease fence(memoryOps);
    GnmMemoryLease commands(memoryOps);
    assert(pixels.acquire({GnmMemoryKind::Flexible, 65536u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(shader.acquire({GnmMemoryKind::Flexible, 512u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(table.acquire({GnmMemoryKind::Flexible, 0x230u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(fence.acquire({GnmMemoryKind::Flexible, 16u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(commands.acquire({GnmMemoryKind::Flexible, 4096u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);

    std::array<GnmCommandView, 2> direct{{{0x100000u, 256u}, {0x200000u, 384u}}};
    std::array<std::uint32_t, 96> suffix{};
    placeTail(suffix.data());
    std::array<std::uint32_t, 128> shaderWords{};
    shaderWords[0] = 0x8F058804u;
    GnmPresentRequest request{};
    request.surface = {0x20c0000000ull, 1920ull * 1088u * 4u, 7u, 1u, 3u, 3u, 2u, 1920u, 1080u, 1920u, SdrTenBitVideoOutFormat, 0u, GpuMode::Base, 0};
    request.submission = {7u, 1u, 3u, 0u, true};
    request.game = {direct.data(), nullptr, 2u, suffix.data(), static_cast<std::uint32_t>(suffix.size()), SdrTenBitVideoOutFormat, 0u, 0u};
    request.resources = {&pixels, &shader, &table, &fence, &commands};
    request.writes = {&context, publishWrites};
    request.clock = {&context, nowNs};
    request.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    request.slot = 0u;

    GnmFramePresenter aliasPresenter(mailbox, 2u, 8u);
    const std::uint64_t originalGameAddress = direct[0].address;
    direct[0].address = commands.view().gpuAddress + 1024u;
    assert(aliasPresenter.prepare(request).error == GnmFramePresentError::InvalidResources);
    assert(context.publishCount == 0u && aliasPresenter.allRetired());
    direct[0].address = originalGameAddress;
    std::array<GnmCommandView, 2> compute{{{commands.view().gpuAddress + 1536u, 256u}, {0u, 0u}}};
    request.game.compute = compute.data();
    assert(aliasPresenter.prepare(request).error == GnmFramePresentError::InvalidResources);
    assert(context.publishCount == 0u && aliasPresenter.allRetired());
    request.game.compute = nullptr;

    GnmFramePresenter diagnosticPresenter(mailbox, 2u, 8u);
    request.surface.gpuMode = GpuMode::Neo;
    const GnmFramePresentResult unsupportedSurface = diagnosticPresenter.prepare(request);
    assert(unsupportedSurface.error == GnmFramePresentError::FramePlanRejected && unsupportedSurface.frameError == FramePlanHandoffError::PlanRejected && unsupportedSurface.compositorError == PlanError::UnsupportedSurface && unsupportedSurface.slotError == GnmSlotError::None && diagnosticPresenter.allRetired());
    FrameMailbox colorMailbox;
    assert(colorMailbox.open({1920u, 1080u}));
    std::vector<std::uint8_t> colorFrame;
    assert(Winshipping::Ps4::Game::buildEarlyColorProbe(colorFrame, 1u, {1920u, 1080u}) && colorMailbox.publish(colorFrame.data(), colorFrame.size()));
    GnmFramePresenter colorPresenter(colorMailbox, 2u, 8u);
    GnmPresentRequest observedRequest = request;
    observedRequest.surface.index = 0u;
    observedRequest.submission.index = 0u;
    observedRequest.descriptorPolicy = GnmDescriptorPolicy::ObservedNeoTarget;
    const GnmFramePresentResult observedPacket = colorPresenter.prepare(observedRequest);
    assert(observedPacket && observedPacket.prepared.packet.count == 3u && observedPacket.prepared.packet.overlayIndex == 2u);
    assert(observedPacket.prepared.frame.plan.plan.descriptorTilingIndex == 10u && observedPacket.prepared.frame.plan.plan.dispatchGroupsX == 16u && observedPacket.prepared.frame.plan.plan.dispatchGroupsY == 16u);
    const auto* observedTable = static_cast<const GnmShaderTable*>(table.view().cpuAddress);
    assert(observedTable->words[0x20u / 4u] == 0x20c00000u && observedTable->words[0x28u / 4u] == 0x710dc77fu && observedTable->words[0x2cu / 4u] == 0x90a00facu && observedTable->words[0x38u / 4u] == 0x01000000u);
    assert(observedTable->words[0x228u / 4u] == (64u | (64u << 16)) && observedTable->words[0x22cu / 4u] == (128u | (128u << 16)));
    assert(std::memcmp(pixels.view().cpuAddress, colorFrame.data() + sizeof(WinshippingPs4RasterHeader), 65536u) == 0);
    assert(colorPresenter.cancelUnsubmitted(observedPacket.prepared) && colorPresenter.allRetired());
    context.publishCount = 0u;
    request.surface.gpuMode = GpuMode::Base;
    request.slot = 2u;
    const GnmFramePresentResult invalidSlot = diagnosticPresenter.prepare(request);
    assert(invalidSlot.error == GnmFramePresentError::SlotUnavailable && invalidSlot.slotError == GnmSlotError::InvalidSlot && invalidSlot.compositorError == PlanError::None && diagnosticPresenter.allRetired());
    request.slot = 0u;

    GnmFramePresenter presenter(mailbox, 2u, 9u);
    const GnmFramePresentResult first = presenter.prepare(request);
    assert(first && first.prepared.packet.count == 3u && first.prepared.packet.overlayIndex == 2u);
    assert(first.prepared.ticket.sequence == 1u && first.prepared.ticket.generation == 9u && presenter.stillCurrent(first.prepared));
    assert(std::memcmp(pixels.view().cpuAddress, firstRaster.data() + sizeof(WinshippingPs4RasterHeader), 256u) == 0);
    assert(std::memcmp(shader.view().cpuAddress, shaderWords.data(), 512u) == 0);
    assert(static_cast<std::uint32_t*>(commands.view().cpuAddress)[0] == 0xC0004600u);
    assert(static_cast<std::uint32_t*>(commands.view().cpuAddress)[55] == 0xC0031502u);
    assert(static_cast<std::uint32_t*>(commands.view().cpuAddress)[69] == 0xC0044700u);
    assert(static_cast<std::uint32_t*>(commands.view().cpuAddress)[89] == suffix[32]);
    assert(context.publishCount == 1u);
    const GnmPresenterMetrics firstMetrics = presenter.metrics();
    assert(firstMetrics.attempts == 1u && firstMetrics.prepared == 1u && firstMetrics.timedSamples == 1u && firstMetrics.lastPrepareNs == 100u);

    request.slot = 1u;
    assert(presenter.prepare(request).error == GnmFramePresentError::ResourceBusy);
    assert(presenter.cancelUnsubmitted(first.prepared));
    assert(presenter.allRetired());
    assert(!presenter.retire(first.prepared, first.prepared.ticket.completionValue()));

    const std::vector<std::uint8_t> secondRaster = raster(2u);
    context.replacementOnPublish = &secondRaster;
    const GnmFramePresentResult revisedDuringUpload = presenter.prepare(request);
    assert(revisedDuringUpload && revisedDuringUpload.prepared.frame.plan.plan.frameSequence == 1u);
    assert(presenter.stillCurrent(revisedDuringUpload.prepared));
    assert(presenter.cancelUnsubmitted(revisedDuringUpload.prepared));
    const GnmFramePresentResult revisedBeforeSubmit = presenter.prepare(request);
    assert(revisedBeforeSubmit && revisedBeforeSubmit.prepared.frame.plan.plan.frameSequence == 2u);
    const std::vector<std::uint8_t> thirdRaster = raster(3u);
    assert(mailbox.publish(thirdRaster.data(), thirdRaster.size()));
    assert(presenter.stillCurrent(revisedBeforeSubmit.prepared));
    assert(presenter.markSubmissionAttempted(revisedBeforeSubmit.prepared));
    NativeFlipCompletionCandidate revisedFlip{};
    revisedFlip.identity = revisedBeforeSubmit.prepared.completionIdentity;
    revisedFlip.handle = revisedFlip.identity.surface.handle;
    revisedFlip.registrationGeneration = revisedFlip.identity.surface.generation;
    revisedFlip.eventSerial = 1u;
    revisedFlip.flipArg = static_cast<std::int64_t>(revisedFlip.identity.flipArg);
    revisedFlip.index = static_cast<std::int32_t>(revisedFlip.identity.surface.index);
    revisedFlip.submittedNs = 2u;
    revisedFlip.observedNs = 1u;
    assert(!presenter.retireAfterFlip(revisedBeforeSubmit.prepared, revisedFlip, revisedBeforeSubmit.prepared.ticket.completionValue()));
    revisedFlip.observedNs = 2u;
    assert(presenter.retireAfterFlip(revisedBeforeSubmit.prepared, revisedFlip, revisedBeforeSubmit.prepared.ticket.completionValue()));

    GnmMemoryLease extraPixels(memoryOps);
    GnmMemoryLease extraShader(memoryOps);
    GnmMemoryLease extraTable(memoryOps);
    GnmMemoryLease extraFence(memoryOps);
    GnmMemoryLease extraCommands(memoryOps);
    assert(extraPixels.acquire({GnmMemoryKind::Flexible, 65536u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(extraShader.acquire({GnmMemoryKind::Flexible, 512u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(extraTable.acquire({GnmMemoryKind::Flexible, 0x230u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(extraFence.acquire({GnmMemoryKind::Flexible, 16u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    assert(extraCommands.acquire({GnmMemoryKind::Flexible, 4096u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    GnmFramePresenter contendedPresenter(mailbox, 2u, 11u);
    GnmPresentRequest firstContendedRequest = request;
    firstContendedRequest.slot = 0u;
    firstContendedRequest.flipArg = 100u;
    const GnmFramePresentResult firstContended = contendedPresenter.prepare(firstContendedRequest);
    assert(firstContended && contendedPresenter.markSubmissionAttempted(firstContended.prepared));
    NativeFlipCompletionCandidate firstContendedFlip{};
    firstContendedFlip.identity = firstContended.prepared.completionIdentity;
    firstContendedFlip.handle = firstContendedFlip.identity.surface.handle;
    firstContendedFlip.registrationGeneration = firstContendedFlip.identity.surface.generation;
    firstContendedFlip.eventSerial = 2u;
    firstContendedFlip.flipArg = static_cast<std::int64_t>(firstContendedFlip.identity.flipArg);
    firstContendedFlip.index = static_cast<std::int32_t>(firstContendedFlip.identity.surface.index);
    firstContendedFlip.submittedNs = 10u;
    firstContendedFlip.observedNs = 10u;
    BlockingPublish blocking{};
    blocking.base = &context;
    GnmPresentRequest secondContendedRequest = request;
    secondContendedRequest.slot = 1u;
    secondContendedRequest.flipArg = 101u;
    secondContendedRequest.resources = {&extraPixels, &extraShader, &extraTable, &extraFence, &extraCommands};
    secondContendedRequest.writes = {&blocking, publishWritesAfterRelease};
    GnmFramePresentResult secondContended{};
    std::thread preparing([&]() { secondContended = contendedPresenter.prepare(secondContendedRequest); });
    {
        std::unique_lock<std::mutex> lock(blocking.mutex);
        blocking.changed.wait(lock, [&]() { return blocking.entered; });
    }
    std::atomic<bool> retirementStarted{};
    std::atomic<bool> retirementDone{};
    std::optional<GnmPresenterRetirementReceipt> contendedReceipt;
    std::thread retiring([&]() {
        retirementStarted.store(true, std::memory_order_release);
        const auto receipt = contendedPresenter.retireAfterFlip(firstContended.prepared, firstContendedFlip, firstContended.prepared.ticket.completionValue());
        if (receipt) contendedReceipt.emplace(*receipt);
        retirementDone.store(true, std::memory_order_release);
    });
    while (!retirementStarted.load(std::memory_order_acquire)) std::this_thread::yield();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const bool returnedWhileLocked = retirementDone.load(std::memory_order_acquire);
    {
        std::lock_guard<std::mutex> lock(blocking.mutex);
        blocking.released = true;
    }
    blocking.changed.notify_all();
    preparing.join();
    retiring.join();
    assert(!returnedWhileLocked && contendedReceipt && secondContended);
    assert(contendedPresenter.cancelUnsubmitted(secondContended.prepared) && contendedPresenter.allRetired());

    context.failPublish = true;
    assert(presenter.prepare(request).error == GnmFramePresentError::PublishFailed);
    context.failPublish = false;
    const GnmFramePresentResult afterFailure = presenter.prepare(request);
    assert(afterFailure);
    assert(presenter.cancelUnsubmitted(afterFailure.prepared));

    context.closeOnPublish = true;
    assert(presenter.prepare(request).error == GnmFramePresentError::StaleFrame);
    context.closeOnPublish = false;
    assert(presenter.prepare(request).error == GnmFramePresentError::NoFrame);
    const GnmPresenterMetrics finalMetrics = presenter.metrics();
    assert(finalMetrics.prepared == 4u && finalMetrics.skipped[static_cast<std::size_t>(GnmFramePresentError::ResourceBusy)] == 1u && finalMetrics.skipped[static_cast<std::size_t>(GnmFramePresentError::PublishFailed)] == 1u && finalMetrics.skipped[static_cast<std::size_t>(GnmFramePresentError::StaleFrame)] == 1u);
    assert(finalMetrics.timedSamples == finalMetrics.attempts && finalMetrics.peakPrepareNs == 100u);
    assert(presenter.allRetired());

    assert(mailbox.open({1920u, 1080u}));
    assert(mailbox.publish(secondRaster.data(), secondRaster.size()));
    GnmFramePresenter pendingPresenter(mailbox, 2u, 10u);
    constexpr std::uint64_t terminalFenceAddress = 0x3000000000ull;
    constexpr std::uint32_t terminalToken = 0x12345678u;
    request.slot = 0u;
    request.terminalFence = {fence.view().gpuAddress, terminalToken};
    assert(pendingPresenter.prepare(request).error == GnmFramePresentError::InvalidResources && pendingPresenter.allRetired());
    request.terminalFence = {direct[0].address, terminalToken};
    const GnmFramePresentResult overlappingTerminal = pendingPresenter.prepare(request);
    assert(overlappingTerminal.error == GnmFramePresentError::PacketRejected && overlappingTerminal.overlayError == GnmIntegratedOverlayError::TerminalRejected && pendingPresenter.allRetired());
    request.terminalFence = {terminalFenceAddress, terminalToken};
    suffix[33] = 0x68750780u;
    const GnmFramePresentResult unsupportedTerminal = pendingPresenter.prepare(request);
    assert(unsupportedTerminal.error == GnmFramePresentError::PacketRejected && unsupportedTerminal.overlayError == GnmIntegratedOverlayError::TerminalRejected && pendingPresenter.allRetired());
    suffix[33] = 0x68750777u;
    const GnmFramePresentResult submitted = pendingPresenter.prepare(request);
    assert(submitted && submitted.prepared.ticket.sequence);
    assert(submitted.prepared.terminalFence.address == terminalFenceAddress && submitted.prepared.terminalFence.token == terminalToken && static_cast<std::uint32_t*>(commands.view().cpuAddress)[90] == 0x68750781u && suffix[33] == 0x68750777u);
    assert(pendingPresenter.markSubmissionAttempted(submitted.prepared));
    assert(!pendingPresenter.cancelUnsubmitted(submitted.prepared));
    assert(!pendingPresenter.retire(submitted.prepared, 0u));
    assert(!pendingPresenter.retire(submitted.prepared, submitted.prepared.ticket.completionValue()));
    assert(!pendingPresenter.allRetired());
    request.slot = 1u;
    assert(pendingPresenter.prepare(request).error == GnmFramePresentError::ResourceBusy);

    static_assert(!std::is_default_constructible_v<GnmTerminalCompletionProof>);
    static_assert(!std::is_default_constructible_v<GnmPresenterRetirementReceipt>);
    GnmCompletionBinding binding{};
    binding.identity = submitted.prepared.completionIdentity;
    binding.terminalFenceAddress = terminalFenceAddress;
    binding.terminalToken = terminalToken;
    binding.preSubmitFenceValue = 0u;
    GnmCompletionProtocol protocol;
    assert(protocol.arm(binding) && !protocol.overlayLeaseProof(binding.identity));
    assert(protocol.markSubmissionAttempted(binding.identity) == GnmCompletionError::None);
    assert(protocol.markOriginalReturned(binding.identity, true) == GnmCompletionError::None);
    const auto before = terminalBefore(terminalFenceAddress, terminalToken);
    const auto after = terminalAfter(before);
    const GnmTerminalCompletionObservation observation{binding.identity, before.data(), after.data(), before.size(), terminalToken, terminalToken, true, true, true, true};
    assert(protocol.observeTerminal(observation) == GnmCompletionError::None);
    const auto proof = protocol.overlayLeaseProof(binding.identity);
    assert(proof && proof->matches(binding.identity));
    GnmPreparedPresent altered = submitted.prepared;
    ++altered.completionIdentity.frameSequence;
    assert(!pendingPresenter.retireVerifiedTerminal(altered, *proof));
    altered = submitted.prepared;
    ++altered.completionIdentity.flipArg;
    assert(!pendingPresenter.retireVerifiedTerminal(altered, *proof));
    altered = submitted.prepared;
    ++altered.packet.overlayWordCount;
    assert(!pendingPresenter.retireVerifiedTerminal(altered, *proof));
    altered = submitted.prepared;
    ++altered.resourceAddresses[0];
    assert(!pendingPresenter.retireVerifiedTerminal(altered, *proof));
    altered = submitted.prepared;
    ++altered.frame.plan.plan.frameSequence;
    assert(!pendingPresenter.retireVerifiedTerminal(altered, *proof));
    altered = submitted.prepared;
    ++altered.terminalFence.token;
    assert(!pendingPresenter.retireVerifiedTerminal(altered, *proof));
    GnmCompletionBinding wrongFenceBinding = binding;
    wrongFenceBinding.terminalFenceAddress += 8u;
    GnmCompletionProtocol wrongFenceProtocol;
    assert(wrongFenceProtocol.arm(wrongFenceBinding));
    assert(wrongFenceProtocol.markSubmissionAttempted(wrongFenceBinding.identity) == GnmCompletionError::None);
    assert(wrongFenceProtocol.markOriginalReturned(wrongFenceBinding.identity, true) == GnmCompletionError::None);
    const auto wrongFenceBefore = terminalBefore(wrongFenceBinding.terminalFenceAddress, wrongFenceBinding.terminalToken);
    const auto wrongFenceAfter = terminalAfter(wrongFenceBefore);
    const GnmTerminalCompletionObservation wrongFenceObservation{wrongFenceBinding.identity, wrongFenceBefore.data(), wrongFenceAfter.data(), wrongFenceBefore.size(), wrongFenceBinding.terminalToken, wrongFenceBinding.terminalToken, true, true, true, true};
    assert(wrongFenceProtocol.observeTerminal(wrongFenceObservation) == GnmCompletionError::None);
    const auto wrongFenceProof = wrongFenceProtocol.overlayLeaseProof(wrongFenceBinding.identity);
    assert(wrongFenceProof && !pendingPresenter.retireVerifiedTerminal(submitted.prepared, *wrongFenceProof));
    assert(!pendingPresenter.allRetired());
    const auto receipt = pendingPresenter.retireVerifiedTerminal(submitted.prepared, *proof);
    assert(receipt && receipt->matches(binding.identity) && pendingPresenter.allRetired());
    assert(!pendingPresenter.retireVerifiedTerminal(submitted.prepared, *proof));
    request.slot = 0u;
    ++request.terminalFence.token;
    const GnmFramePresentResult reused = pendingPresenter.prepare(request);
    assert(reused && reused.prepared.ticket.sequence != submitted.prepared.ticket.sequence && !pendingPresenter.retireVerifiedTerminal(reused.prepared, *proof));
    assert(pendingPresenter.cancelUnsubmitted(reused.prepared) && pendingPresenter.allRetired());

    request.terminalFence = {};
    const GnmFramePresentResult ordinary = pendingPresenter.prepare(request);
    assert(ordinary && !ordinary.prepared.terminalFence.address);
    assert(pendingPresenter.markSubmissionAttempted(ordinary.prepared));
    GnmCompletionBinding unrelatedBinding{};
    unrelatedBinding.identity = ordinary.prepared.completionIdentity;
    unrelatedBinding.terminalFenceAddress = terminalFenceAddress;
    unrelatedBinding.terminalToken = terminalToken + 2u;
    GnmCompletionProtocol unrelatedProtocol;
    assert(unrelatedProtocol.arm(unrelatedBinding));
    assert(unrelatedProtocol.markSubmissionAttempted(unrelatedBinding.identity) == GnmCompletionError::None);
    assert(unrelatedProtocol.markOriginalReturned(unrelatedBinding.identity, true) == GnmCompletionError::None);
    const auto unrelatedBefore = terminalBefore(unrelatedBinding.terminalFenceAddress, unrelatedBinding.terminalToken);
    const auto unrelatedAfter = terminalAfter(unrelatedBefore);
    const GnmTerminalCompletionObservation unrelatedObservation{unrelatedBinding.identity, unrelatedBefore.data(), unrelatedAfter.data(), unrelatedBefore.size(), unrelatedBinding.terminalToken, unrelatedBinding.terminalToken, true, true, true, true};
    assert(unrelatedProtocol.observeTerminal(unrelatedObservation) == GnmCompletionError::None);
    const auto unrelatedProof = unrelatedProtocol.overlayLeaseProof(unrelatedBinding.identity);
    assert(unrelatedProof && !pendingPresenter.retireVerifiedTerminal(ordinary.prepared, *unrelatedProof));

    // A production presenter owns one pinned pixel lease. Reusing a published mailbox revision skips its large CPU copy, while any changed revision or lease must upload again.
    GnmFramePresenter cachedPresenter(mailbox, 1u, 12u);
    request.reusePublishedPixels = true;
    const GnmFramePresentResult cachedFirst = cachedPresenter.prepare(request);
    assert(cachedFirst && cachedPresenter.cancelUnsubmitted(cachedFirst.prepared));
    auto* uploadedPixels = static_cast<std::uint8_t*>(pixels.view().cpuAddress);
    uploadedPixels[0] = 0xa5u;
    const GnmFramePresentResult cachedSecond = cachedPresenter.prepare(request);
    assert(cachedSecond && uploadedPixels[0] == 0xa5u && cachedPresenter.cancelUnsubmitted(cachedSecond.prepared));
    std::vector<std::uint8_t> changedRaster = raster(3u);
    changedRaster[sizeof(WinshippingPs4RasterHeader)] = 0x4du;
    assert(mailbox.publish(changedRaster.data(), changedRaster.size()));
    const GnmFramePresentResult changedFrame = cachedPresenter.prepare(request);
    assert(changedFrame && uploadedPixels[0] == 0x4du && cachedPresenter.cancelUnsubmitted(changedFrame.prepared));
    request.resources.pixels = &extraPixels;
    const GnmFramePresentResult changedLease = cachedPresenter.prepare(request);
    assert(changedLease && static_cast<std::uint8_t*>(extraPixels.view().cpuAddress)[0] == 0x4du && cachedPresenter.cancelUnsubmitted(changedLease.prepared));
    request.resources.pixels = &pixels;
    std::vector<std::uint8_t> failedRaster = raster(4u);
    failedRaster[sizeof(WinshippingPs4RasterHeader)] = 0x79u;
    assert(mailbox.publish(failedRaster.data(), failedRaster.size()));
    context.failPublish = true;
    assert(cachedPresenter.prepare(request).error == GnmFramePresentError::PublishFailed);
    context.failPublish = false;
    uploadedPixels[0] = 0xa5u;
    const GnmFramePresentResult afterCachedFailure = cachedPresenter.prepare(request);
    assert(afterCachedFailure && uploadedPixels[0] == 0x79u && cachedPresenter.cancelUnsubmitted(afterCachedFailure.prepared));
    const GnmPresenterMetrics cacheMetrics = cachedPresenter.metrics();
    assert(cacheMetrics.pixelUploads == 5u && cacheMetrics.pixelCacheHits == 1u);

    // The synthetic fixture invoked no GPU submit, so its backing allocations can be freed at process end.
    assert(pixels.release(true) == GnmMemoryError::None);
    assert(shader.release(true) == GnmMemoryError::None);
    assert(table.release(true) == GnmMemoryError::None);
    assert(fence.release(true) == GnmMemoryError::None);
    assert(commands.release(true) == GnmMemoryError::None);
}
