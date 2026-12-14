#include "platform/ps4/display/ingame/GnmPublishPolicy.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct FakeMemory {
    std::uintptr_t address{};
    std::uint64_t directOffset{};
    bool mappingVerified{true};
    unsigned allocateCalls{};
    unsigned mapCalls{};
    unsigned unmapCalls{};
    unsigned releaseCalls{};

    static std::int32_t mapFlexible(void* context, void** output, std::size_t, std::uint32_t protection, std::uint32_t flags) {
        auto& self = *static_cast<FakeMemory*>(context);
        assert(protection == GnmCpuGpuReadWrite && flags == 0u);
        ++self.mapCalls;
        *output = reinterpret_cast<void*>(self.address);
        return 0;
    }

    static std::int32_t allocateDirect(void* context, std::size_t, std::size_t alignment, GnmDirectMemoryType, std::uint64_t& output) {
        auto& self = *static_cast<FakeMemory*>(context);
        assert(alignment == GnmMemoryPageBytes);
        ++self.allocateCalls;
        output = self.directOffset;
        return 0;
    }

    static std::int32_t mapDirect(void* context, void** output, std::size_t, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
        auto& self = *static_cast<FakeMemory*>(context);
        assert(protection == GnmCpuGpuReadWrite && offset == self.directOffset && alignment == GnmMemoryPageBytes);
        ++self.mapCalls;
        *output = reinterpret_cast<void*>(self.address);
        return 0;
    }

    static bool verifyGpuMapping(void* context, void* address, std::size_t bytes, std::uint32_t protection) {
        auto& self = *static_cast<FakeMemory*>(context);
        assert(address == reinterpret_cast<void*>(self.address) && bytes >= GnmMemoryPageBytes && protection == GnmCpuGpuReadWrite);
        return self.mappingVerified;
    }

    static std::int32_t unmap(void* context, void* address, std::size_t bytes) {
        auto& self = *static_cast<FakeMemory*>(context);
        assert(address == reinterpret_cast<void*>(self.address) && bytes >= GnmMemoryPageBytes);
        ++self.unmapCalls;
        return 0;
    }

    static std::int32_t releaseDirect(void* context, std::uint64_t offset, std::size_t bytes) {
        auto& self = *static_cast<FakeMemory*>(context);
        assert(offset == self.directOffset && bytes >= GnmMemoryPageBytes);
        ++self.releaseCalls;
        return 0;
    }

    GnmMemoryOps ops() { return {this, mapFlexible, allocateDirect, mapDirect, verifyGpuMapping, unmap, releaseDirect}; }
};

struct PublishProbe {
    std::uint64_t failAddress{};
    unsigned verified{};
    unsigned flushed{};

    static bool verifyGpuMapping(void* context, const GnmMemoryView& view) {
        auto& self = *static_cast<PublishProbe*>(context);
        ++self.verified;
        return view.cpuAddress && view.usableBytes >= view.requestedBytes && view.gpuAddress != self.failAddress;
    }

    static void flushGarlic(void* context) { ++static_cast<PublishProbe*>(context)->flushed; }

    GnmPublishOps ops() { return {this, verifyGpuMapping, flushGarlic}; }
};

std::array<GnmMemoryView, GnmPresenterMemoryCount> viewsFor(const GnmPresenterResources& resources) { return {{resources.pixels->view(), resources.shader->view(), resources.table->view(), resources.fence->view(), resources.commands->view()}}; }

}

int main() {
    std::array<GnmMemoryRequest, GnmPresenterMemoryCount> requests{};
    assert(makeGnmPresenterMemoryRequests({0x10000u, 0x2000u, 0x1000u, 0x8000u}, requests));
    for (std::size_t index = 0; index < requests.size(); ++index) {
        assert(requests[index].kind == GnmMemoryKind::Direct && requests[index].alignment == GnmMemoryPageBytes);
        assert(requests[index].directType == (index == 3u ? GnmDirectMemoryType::Onion : GnmDirectMemoryType::Garlic));
    }
    assert(requests[3].bytes == 16u);
    assert(!makeGnmPresenterMemoryRequests({0u, 1u, 1u, 1u}, requests));
    assert(requests[0].bytes == 0u && requests[3].bytes == 0u);
    assert(!makeGnmPresenterMemoryRequests({1u, 64u * 1024u * 1024u + 1u, 1u, 1u}, requests));
    assert(makeGnmPresenterMemoryRequests({0x10000u, 0x2000u, 0x1000u, 0x8000u}, requests));

    FakeMemory pixelMemory{0x10000000u, 0x200000u};
    FakeMemory shaderMemory{0x10010000u, 0x210000u};
    FakeMemory tableMemory{0x10020000u, 0x220000u};
    FakeMemory fenceMemory{0x10030000u, 0x230000u};
    FakeMemory commandMemory{0x10040000u, 0x240000u};
    GnmMemoryLease pixels(pixelMemory.ops());
    GnmMemoryLease shader(shaderMemory.ops());
    GnmMemoryLease table(tableMemory.ops());
    GnmMemoryLease fence(fenceMemory.ops());
    GnmMemoryLease commands(commandMemory.ops());
    assert(pixels.acquire(requests[0]) == GnmMemoryError::None);
    assert(shader.acquire(requests[1]) == GnmMemoryError::None);
    assert(table.acquire(requests[2]) == GnmMemoryError::None);
    assert(fence.acquire(requests[3]) == GnmMemoryError::None);
    assert(commands.acquire(requests[4]) == GnmMemoryError::None);
    assert(pixels.mappedAs(GnmMemoryKind::Direct, GnmDirectMemoryType::Garlic));
    assert(fence.mappedAs(GnmMemoryKind::Direct, GnmDirectMemoryType::Onion));
    const GnmPresenterResources resources{&pixels, &shader, &table, &fence, &commands};
    const auto views = viewsFor(resources);
    PublishProbe probe;
    GnmPublishPolicy policy(resources, probe.ops());
    const auto writes = policy.writeOps();
    assert(writes.context == &policy && writes.publish(writes.context, views.data(), views.size()));
    assert(probe.verified == 5u && probe.flushed == 1u);

    assert(!writes.publish(nullptr, views.data(), views.size()));
    assert(!writes.publish(writes.context, nullptr, views.size()));
    assert(!writes.publish(writes.context, views.data(), views.size() - 1u));
    auto mismatched = views;
    mismatched[0].gpuAddress += GnmMemoryPageBytes;
    assert(!writes.publish(writes.context, mismatched.data(), mismatched.size()));
    mismatched = views;
    mismatched[4].requestedBytes -= 1u;
    assert(!writes.publish(writes.context, mismatched.data(), mismatched.size()));
    assert(probe.flushed == 1u);

    probe.failAddress = views[2].gpuAddress;
    assert(!writes.publish(writes.context, views.data(), views.size()) && probe.flushed == 1u);
    probe.failAddress = 0u;
    GnmPublishOps missingFlush = probe.ops();
    missingFlush.flushGarlic = nullptr;
    GnmPublishPolicy noFlush(resources, missingFlush);
    assert(!noFlush.publish(views.data(), views.size()) && probe.flushed == 1u);

    FakeMemory wrongFenceMemory{0x10050000u, 0x250000u};
    GnmMemoryLease wrongFence(wrongFenceMemory.ops());
    assert(wrongFence.acquire({GnmMemoryKind::Direct, 16u, GnmMemoryPageBytes, GnmDirectMemoryType::Garlic}) == GnmMemoryError::None);
    GnmPresenterResources wrongFenceResources = resources;
    wrongFenceResources.fence = &wrongFence;
    GnmPublishPolicy wrongFencePolicy(wrongFenceResources, probe.ops());
    const auto wrongFenceViews = viewsFor(wrongFenceResources);
    assert(!wrongFencePolicy.publish(wrongFenceViews.data(), wrongFenceViews.size()) && probe.flushed == 1u);

    FakeMemory oversizedFenceMemory{0x10080000u, 0x280000u};
    GnmMemoryLease oversizedFence(oversizedFenceMemory.ops());
    assert(oversizedFence.acquire({GnmMemoryKind::Direct, 32u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    GnmPresenterResources oversizedFenceResources = resources;
    oversizedFenceResources.fence = &oversizedFence;
    GnmPublishPolicy oversizedFencePolicy(oversizedFenceResources, probe.ops());
    const auto oversizedFenceViews = viewsFor(oversizedFenceResources);
    assert(!oversizedFencePolicy.publish(oversizedFenceViews.data(), oversizedFenceViews.size()) && probe.flushed == 1u);

    FakeMemory wrongPixelMemory{0x10060000u, 0x260000u};
    GnmMemoryLease wrongPixels(wrongPixelMemory.ops());
    assert(wrongPixels.acquire({GnmMemoryKind::Direct, 0x10000u, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}) == GnmMemoryError::None);
    GnmPresenterResources wrongPixelResources = resources;
    wrongPixelResources.pixels = &wrongPixels;
    GnmPublishPolicy wrongPixelPolicy(wrongPixelResources, probe.ops());
    const auto wrongPixelViews = viewsFor(wrongPixelResources);
    assert(!wrongPixelPolicy.publish(wrongPixelViews.data(), wrongPixelViews.size()) && probe.flushed == 1u);

    FakeMemory flexiblePixelMemory{0x10070000u, 0x270000u};
    GnmMemoryLease flexiblePixels(flexiblePixelMemory.ops());
    assert(flexiblePixels.acquire({GnmMemoryKind::Flexible, 0x10000u, GnmMemoryPageBytes, GnmDirectMemoryType::Garlic}) == GnmMemoryError::None);
    GnmPresenterResources flexibleResources = resources;
    flexibleResources.pixels = &flexiblePixels;
    GnmPublishPolicy flexiblePolicy(flexibleResources, probe.ops());
    const auto flexibleViews = viewsFor(flexibleResources);
    assert(!flexiblePolicy.publish(flexibleViews.data(), flexibleViews.size()) && probe.flushed == 1u);

    assert(fence.release(true) == GnmMemoryError::None);
    assert(!fence.mappedAs(GnmMemoryKind::Direct, GnmDirectMemoryType::Onion));
    assert(!policy.publish(views.data(), views.size()) && probe.flushed == 1u);
    assert(pixels.release(true) == GnmMemoryError::None);
    assert(shader.release(true) == GnmMemoryError::None);
    assert(table.release(true) == GnmMemoryError::None);
    assert(commands.release(true) == GnmMemoryError::None);
    assert(wrongFence.release(true) == GnmMemoryError::None);
    assert(oversizedFence.release(true) == GnmMemoryError::None);
    assert(wrongPixels.release(true) == GnmMemoryError::None);
    assert(flexiblePixels.release(true) == GnmMemoryError::None);
}
