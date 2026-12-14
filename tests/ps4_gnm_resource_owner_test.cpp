#include "platform/ps4/display/ingame/GnmResourceOwner.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct FakePool {
    unsigned allocations{};
    unsigned maps{};
    unsigned unmaps{};
    unsigned releases{};
    unsigned verifies{};
    unsigned flushes{};
    unsigned failMapAt{};
    bool failUnmapOnce{};
    std::array<GnmDirectMemoryType, 16> allocationTypes{};

    static std::uint64_t offsetFor(unsigned index) { return 0x200000u + static_cast<std::uint64_t>(index) * 0x1000000u; }
    static std::uintptr_t addressFor(unsigned index) { return 0x10000000u + static_cast<std::uintptr_t>(index) * 0x1000000u; }

    static std::int32_t allocate(void* context, std::size_t bytes, std::size_t alignment, GnmDirectMemoryType type, std::uint64_t& offset) {
        auto& self = *static_cast<FakePool*>(context);
        assert(bytes >= GnmMemoryPageBytes && alignment == GnmMemoryPageBytes && self.allocations < self.allocationTypes.size());
        const unsigned index = self.allocations++;
        self.allocationTypes[index] = type;
        offset = offsetFor(index);
        return 0;
    }

    static std::int32_t map(void* context, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
        auto& self = *static_cast<FakePool*>(context);
        assert(bytes >= GnmMemoryPageBytes && protection == GnmCpuGpuReadWrite && alignment == GnmMemoryPageBytes);
        const unsigned index = static_cast<unsigned>((offset - offsetFor(0)) / 0x1000000u);
        assert(index < self.allocations && offset == offsetFor(index));
        ++self.maps;
        if (self.failMapAt && self.maps == self.failMapAt) return -1;
        *output = reinterpret_cast<void*>(addressFor(index));
        return 0;
    }

    static bool verify(void* context, void* address, std::size_t bytes, std::uint32_t protection) {
        auto& self = *static_cast<FakePool*>(context);
        assert(address && bytes >= GnmMemoryPageBytes && protection == GnmCpuGpuReadWrite);
        ++self.verifies;
        return true;
    }

    static std::int32_t unmap(void* context, void* address, std::size_t bytes) {
        auto& self = *static_cast<FakePool*>(context);
        assert(address && bytes >= GnmMemoryPageBytes);
        ++self.unmaps;
        if (self.failUnmapOnce) { self.failUnmapOnce = false; return -1; }
        return 0;
    }

    static std::int32_t release(void* context, std::uint64_t offset, std::size_t bytes) {
        auto& self = *static_cast<FakePool*>(context);
        assert(offset >= offsetFor(0) && bytes >= GnmMemoryPageBytes);
        ++self.releases;
        return 0;
    }

    static bool verifyPublish(void* context, const GnmMemoryView& view) {
        auto& self = *static_cast<FakePool*>(context);
        assert(view.cpuAddress && view.gpuAddress == reinterpret_cast<std::uintptr_t>(view.cpuAddress));
        ++self.verifies;
        return true;
    }

    static void flush(void* context) { ++static_cast<FakePool*>(context)->flushes; }

    GnmMemoryOps memoryOps() { return {this, nullptr, allocate, map, verify, unmap, release}; }
    GnmPublishOps publishOps() { return {this, verifyPublish, flush}; }
};

std::array<GnmMemoryView, GnmPresenterMemoryCount> viewsFor(const GnmPresenterResources& resources) { return {{resources.pixels->view(), resources.shader->view(), resources.table->view(), resources.fence->view(), resources.commands->view()}}; }

constexpr GnmPresenterMemorySizes Sizes{0x200000u, 0x2000u, 0x1000u, 0x8000u};

}

int main() {
    FakePool pool;
    GnmResourceOwner owner(pool.memoryOps(), pool.publishOps());
    assert(!owner.ready() && !owner.submitted());
    assert(owner.acquire({}) == GnmMemoryError::InvalidRequest && pool.allocations == 0u);
    assert(owner.acquire(Sizes) == GnmMemoryError::None && owner.ready());
    assert(pool.allocations == 5u && pool.maps == 5u);
    for (unsigned index = 0; index < 5u; ++index) assert(pool.allocationTypes[index] == (index == 3u ? GnmDirectMemoryType::Onion : GnmDirectMemoryType::Garlic));
    const auto resources = owner.resources();
    const auto views = viewsFor(resources);
    const auto writes = owner.writeOps();
    assert(writes.context == &owner && writes.publish(writes.context, views.data(), views.size()));
    assert(pool.flushes == 1u && pool.verifies == 10u);
    assert(owner.acquire(Sizes) == GnmMemoryError::AlreadyAllocated);
    assert(owner.releaseUnsubmitted() == GnmMemoryError::None);
    assert(pool.unmaps == 5u && pool.releases == 5u && !owner.ready());
    assert(!writes.publish(writes.context, views.data(), views.size()));
    assert(owner.releaseUnsubmitted() == GnmMemoryError::NotAllocated);

    FakePool partial;
    partial.failMapAt = 3u;
    GnmResourceOwner failed(partial.memoryOps(), partial.publishOps());
    assert(failed.acquire(Sizes) == GnmMemoryError::MappingFailed);
    assert(partial.allocations == 3u && partial.releases == 3u && partial.unmaps == 2u);
    assert(!failed.ready() && !failed.submitted());
    partial.failMapAt = 0u;
    assert(failed.acquire(Sizes) == GnmMemoryError::None);
    partial.failUnmapOnce = true;
    assert(failed.releaseUnsubmitted() == GnmMemoryError::UnmapFailed);
    assert(!failed.ready() && !failed.resources().pixels);
    assert(failed.acquire(Sizes) == GnmMemoryError::AlreadyAllocated);
    assert(failed.releaseUnsubmitted() == GnmMemoryError::None);
    assert(failed.acquire(Sizes) == GnmMemoryError::None);
    assert(failed.releaseUnsubmitted() == GnmMemoryError::None);

    FakePool retained;
    GnmResourceOwner submitted(retained.memoryOps(), retained.publishOps());
    assert(submitted.acquire(Sizes) == GnmMemoryError::None);
    const auto retainedResources = submitted.resources();
    const auto retainedViews = viewsFor(retainedResources);
    GnmPreparedPresent retainedPrepared{};
    retainedPrepared.ticket = {0u, 1u, 1u};
    retainedPrepared.packet.count = 1u;
    retainedPrepared.frame.plan.plan.frameSequence = 1u;
    retainedPrepared.completionIdentity.ticket = retainedPrepared.ticket;
    retainedPrepared.completionIdentity.packet = retainedPrepared.packet;
    retainedPrepared.completionIdentity.frameSequence = retainedPrepared.frame.plan.plan.frameSequence;
    for (std::size_t index = 0; index < retainedViews.size(); ++index) retainedPrepared.resourceAddresses[index] = retainedViews[index].gpuAddress;
    const auto retainedWrites = submitted.writeOps();
    const auto retainedAttempt = submitted.attemptOps();
    FakePool otherPool;
    GnmResourceOwner other(otherPool.memoryOps(), otherPool.publishOps());
    assert(other.acquire(Sizes) == GnmMemoryError::None);
    assert(!retainedAttempt.markAttempted(retainedAttempt.context, other.resources(), retainedPrepared) && submitted.ready() && !submitted.submitted());
    assert(other.releaseUnsubmitted() == GnmMemoryError::None);
    GnmPreparedPresent wrongPrepared = retainedPrepared;
    ++wrongPrepared.resourceAddresses[0];
    assert(!retainedAttempt.markAttempted(retainedAttempt.context, retainedResources, wrongPrepared) && submitted.ready());
    wrongPrepared = retainedPrepared;
    ++wrongPrepared.completionIdentity.ticket.sequence;
    assert(!retainedAttempt.markAttempted(retainedAttempt.context, retainedResources, wrongPrepared) && submitted.ready());
    assert(retainedAttempt.context == &submitted && retainedAttempt.markAttempted(retainedAttempt.context, retainedResources, retainedPrepared) && submitted.submitted());
    assert(!submitted.ready() && !submitted.resources().pixels && !submitted.writeOps().publish);
    assert(!retainedWrites.publish(retainedWrites.context, retainedViews.data(), retainedViews.size()));
    assert(!submitted.markSubmissionAttempted(retainedResources, retainedPrepared));
    assert(submitted.releaseUnsubmitted() == GnmMemoryError::GpuWorkPending);
    assert(submitted.acquire(Sizes) == GnmMemoryError::AlreadyAllocated);
    assert(retained.unmaps == 0u && retained.releases == 0u);
}
