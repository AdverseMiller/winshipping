#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"
#include "platform/ps4/display/ingame/GnmResourceOwner.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <vector>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct FakePool {
    std::uint32_t allocations{};
    std::uint32_t unmaps{};
    std::uint32_t releases{};

    static std::int32_t allocate(void* context, std::size_t, std::size_t, GnmDirectMemoryType, std::uint64_t& offset) {
        auto& pool = *static_cast<FakePool*>(context);
        offset = 0x200000u + static_cast<std::uint64_t>(pool.allocations++) * 0x1000000u;
        return 0;
    }

    static std::int32_t map(void*, void** output, std::size_t bytes, std::uint32_t, std::uint64_t, std::size_t alignment) {
        *output = std::aligned_alloc(alignment, bytes);
        return *output ? 0 : -1;
    }

    static bool verify(void*, void* address, std::size_t, std::uint32_t) { return address != nullptr; }
    static std::int32_t unmap(void* context, void* address, std::size_t) { std::free(address); ++static_cast<FakePool*>(context)->unmaps; return 0; }
    static std::int32_t release(void* context, std::uint64_t, std::size_t) { ++static_cast<FakePool*>(context)->releases; return 0; }
    static bool verifyPublish(void*, const GnmMemoryView& view) { return view.cpuAddress && view.gpuAddress == reinterpret_cast<std::uintptr_t>(view.cpuAddress); }
    static void flush(void*) {}

    GnmMemoryOps memoryOps() { return {this, nullptr, allocate, map, verify, unmap, release}; }
    GnmPublishOps publishOps() { return {this, verifyPublish, flush}; }
};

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
    std::vector<std::uint8_t> result(header.totalBytes);
    std::memcpy(result.data(), &header, sizeof(header));
    for (std::size_t index = sizeof(header); index < result.size(); ++index) result[index] = static_cast<std::uint8_t>(index);
    return result;
}

using Tail = std::array<std::uint32_t, 64>;

Tail beforeTail(std::uint64_t address, std::uint32_t token) {
    Tail tail{};
    tail[0] = 0xC03E1000u;
    tail[1] = 0x68750781u;
    tail[2] = static_cast<std::uint32_t>(address);
    tail[3] = static_cast<std::uint32_t>(address >> 32);
    tail[4] = token;
    tail[5] = 0x28u;
    tail[58] = 0xC0044700u;
    return tail;
}

Tail afterTail(const Tail& before) {
    Tail tail = before;
    tail[0] = 0xC0033700u;
    tail[1] = 0x500u;
    tail[2] = 0x120000u;
    tail[3] = 0u;
    tail[4] = 1u;
    tail[5] = 0xC0331000u;
    tail[6] = 0x68750776u;
    tail[59] = 0x500u | (before[5] & 0x3fu) | ((before[6] & 0x3fu) << 12);
    tail[60] = before[2] & ~3u;
    tail[61] = 0x22000000u | (before[3] & 0xffffu);
    tail[62] = before[4];
    tail[63] = 0u;
    return tail;
}

std::optional<GnmTerminalCompletionProof> prove(GnmCompletionProtocol& protocol, const GnmPreparedPresent& prepared, std::uint64_t fenceAddress, std::uint32_t token) {
    GnmCompletionBinding binding{};
    binding.identity = prepared.completionIdentity;
    binding.terminalFenceAddress = fenceAddress;
    binding.terminalToken = token;
    assert(protocol.arm(binding));
    assert(protocol.markSubmissionAttempted(binding.identity) == GnmCompletionError::None);
    assert(protocol.markOriginalReturned(binding.identity, true) == GnmCompletionError::None);
    const Tail before = beforeTail(fenceAddress, token);
    const Tail after = afterTail(before);
    const GnmTerminalCompletionObservation observed{binding.identity, before.data(), after.data(), before.size(), token, token, true, true, true, true};
    assert(protocol.observeTerminal(observed) == GnmCompletionError::None);
    return protocol.overlayLeaseProof(binding.identity);
}

}

int main() {
    FrameMailbox mailbox;
    assert(mailbox.open({1920u, 1080u}));
    const auto firstRaster = raster(1u);
    assert(mailbox.publish(firstRaster.data(), firstRaster.size()));
    FakePool pool;
    GnmResourceOwner owner(pool.memoryOps(), pool.publishOps());
    assert(owner.acquire({0x200000u, 0x2000u, 0x1000u, 0x8000u}) == GnmMemoryError::None);
    std::array<GnmCommandView, 2> direct{{{0x100000u, 256u}, {0x200000u, 384u}}};
    std::array<std::uint32_t, 96> suffix{};
    suffix[32] = 0xC03E1000u;
    suffix[33] = 0x68750777u;
    std::array<std::uint32_t, 128> shaderWords{};
    shaderWords[0] = 0x8F058804u;
    GnmPresentRequest request{};
    request.surface = {0x20c0000000ull, 1920ull * 1088u * 4u, 7u, 1u, 3u, 3u, 2u, 1920u, 1080u, 1920u, SdrTenBitVideoOutFormat, 0u, GpuMode::Base};
    request.surface.registrationGroup = 0;
    request.submission = {7u, 1u, 3u, 0u, true};
    request.game = {direct.data(), nullptr, 2u, suffix.data(), static_cast<std::uint32_t>(suffix.size()), SdrTenBitVideoOutFormat, 0u, 0u};
    request.resources = owner.resources();
    request.writes = owner.writeOps();
    request.shader = {shaderWords.data(), static_cast<std::uint32_t>(shaderWords.size()), 0x002c0082u, 0x00000184u};
    request.slot = 0u;
    request.flipArg = 42u;
    request.terminalFence = {0x10000000u, 0x12345678u};
    GnmFramePresenter presenter(mailbox, 1u, 9u);
    const GnmFramePresentResult first = presenter.prepare(request);
    assert(first && presenter.markSubmissionAttempted(first.prepared) && owner.markSubmissionAttempted(request.resources, first.prepared));
    assert(owner.submitted() && !owner.ready());
    GnmCompletionProtocol firstProtocol;
    auto firstProof = prove(firstProtocol, first.prepared, 0x10000000u, 0x12345678u);
    assert(firstProof);
    const auto firstReceipt = presenter.retireVerifiedTerminal(first.prepared, *firstProof);
    assert(firstReceipt && owner.completeVerifiedTerminal(*firstProof, *firstReceipt));
    assert(owner.ready() && presenter.allRetired() && !owner.completeVerifiedTerminal(*firstProof, *firstReceipt));

    const auto secondRaster = raster(2u);
    assert(mailbox.publish(secondRaster.data(), secondRaster.size()));
    request.resources = owner.resources();
    request.writes = owner.writeOps();
    request.terminalFence.token = 0x12345679u;
    const GnmFramePresentResult second = presenter.prepare(request);
    assert(second && second.prepared.ticket.sequence != first.prepared.ticket.sequence);
    assert(presenter.markSubmissionAttempted(second.prepared) && owner.markSubmissionAttempted(request.resources, second.prepared));
    assert(!owner.completeVerifiedTerminal(*firstProof, *firstReceipt) && owner.submitted());
    GnmCompletionProtocol secondProtocol;
    auto secondProof = prove(secondProtocol, second.prepared, 0x10000000u, 0x12345679u);
    assert(secondProof);
    const auto secondReceipt = presenter.retireVerifiedTerminal(second.prepared, *secondProof);
    assert(secondReceipt && owner.completeVerifiedTerminal(*secondProof, *secondReceipt));
    assert(owner.ready() && presenter.allRetired());

    request.resources = owner.resources();
    request.writes = owner.writeOps();
    request.terminalFence = {};
    request.flipArg = 43u;
    const GnmFramePresentResult flipSubmitted = presenter.prepare(request);
    assert(flipSubmitted && presenter.markSubmissionAttempted(flipSubmitted.prepared) && owner.markSubmissionAttempted(request.resources, flipSubmitted.prepared));
    NativeFlipCompletionCandidate flip{};
    flip.identity = flipSubmitted.prepared.completionIdentity;
    flip.handle = flip.identity.surface.handle;
    flip.registrationGeneration = flip.identity.surface.generation;
    flip.eventSerial = 3u;
    flip.flipArg = static_cast<std::int64_t>(flip.identity.flipArg);
    flip.index = static_cast<std::int32_t>(flip.identity.surface.index);
    flip.submittedNs = 10u;
    flip.observedNs = 9u;
    assert(!presenter.retireAfterFlip(flipSubmitted.prepared, flip, flipSubmitted.prepared.ticket.completionValue()) && owner.submitted());
    flip.observedNs = 10u;
    const auto flipReceipt = presenter.retireAfterFlip(flipSubmitted.prepared, flip, flipSubmitted.prepared.ticket.completionValue());
    assert(flipReceipt);
    flip.observedNs = 9u;
    assert(!owner.completeAfterFlip(flip, *flipReceipt) && owner.submitted());
    flip.observedNs = 10u;
    assert(owner.completeAfterFlip(flip, *flipReceipt) && owner.ready() && presenter.allRetired());
    assert(owner.releaseUnsubmitted() == GnmMemoryError::None);
    assert(pool.unmaps == 5u && pool.releases == 5u);
}
