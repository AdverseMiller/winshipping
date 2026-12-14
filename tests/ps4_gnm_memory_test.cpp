#include "platform/ps4/display/ingame/GnmMemory.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>

using Winshipping::Ps4::Ingame::GnmCpuGpuReadWrite;
using Winshipping::Ps4::Ingame::GnmDirectMemoryType;
using Winshipping::Ps4::Ingame::GnmMemoryError;
using Winshipping::Ps4::Ingame::GnmMemoryKind;
using Winshipping::Ps4::Ingame::GnmMemoryLease;
using Winshipping::Ps4::Ingame::GnmMemoryOps;
using Winshipping::Ps4::Ingame::GnmMemoryRequest;

namespace {

struct Fixture {
    std::uintptr_t address{0x1000000u};
    std::uint64_t physical{0x400000u};
    std::int32_t mapFlexibleResult{};
    std::int32_t allocateDirectResult{};
    std::int32_t mapDirectResult{};
    std::int32_t unmapResult{};
    std::int32_t releaseResult{};
    bool returnFlexiblePointerOnError{};
    bool returnPhysicalOnError{};
    bool returnDirectPointerOnError{};
    bool mappingVerified{true};
    unsigned flexibleCalls{};
    unsigned directAllocationCalls{};
    unsigned directMapCalls{};
    unsigned verifyCalls{};
    unsigned unmapCalls{};
    unsigned releaseCalls{};
    std::size_t lastBytes{};
    std::size_t lastAlignment{};
    std::uint32_t lastProtection{};
    void* lastUnmapped{};
    std::uint64_t lastReleased{};

    static std::int32_t mapFlexible(void* context, void** output, std::size_t bytes, std::uint32_t protection, std::uint32_t flags) {
        auto& self = *static_cast<Fixture*>(context);
        ++self.flexibleCalls;
        self.lastBytes = bytes;
        self.lastProtection = protection;
        assert(flags == 0);
        if (!self.mapFlexibleResult || self.returnFlexiblePointerOnError) *output = reinterpret_cast<void*>(self.address);
        return self.mapFlexibleResult;
    }

    static std::int32_t allocateDirect(void* context, std::size_t bytes, std::size_t alignment, GnmDirectMemoryType type, std::uint64_t& offset) {
        auto& self = *static_cast<Fixture*>(context);
        ++self.directAllocationCalls;
        self.lastBytes = bytes;
        self.lastAlignment = alignment;
        assert(type == GnmDirectMemoryType::Onion || type == GnmDirectMemoryType::Garlic);
        if (!self.allocateDirectResult || self.returnPhysicalOnError) offset = self.physical;
        return self.allocateDirectResult;
    }

    static std::int32_t mapDirect(void* context, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
        auto& self = *static_cast<Fixture*>(context);
        ++self.directMapCalls;
        self.lastBytes = bytes;
        self.lastProtection = protection;
        self.lastAlignment = alignment;
        assert(offset == self.physical);
        if (!self.mapDirectResult || self.returnDirectPointerOnError) *output = reinterpret_cast<void*>(self.address);
        return self.mapDirectResult;
    }

    static bool verifyGpuMapping(void* context, void* raw, std::size_t bytes, std::uint32_t protection) {
        auto& self = *static_cast<Fixture*>(context);
        ++self.verifyCalls;
        assert(raw == reinterpret_cast<void*>(self.address) && bytes == self.lastBytes && protection == GnmCpuGpuReadWrite);
        return self.mappingVerified;
    }

    static std::int32_t unmap(void* context, void* raw, std::size_t bytes) {
        auto& self = *static_cast<Fixture*>(context);
        ++self.unmapCalls;
        self.lastUnmapped = raw;
        assert(bytes == self.lastBytes);
        return self.unmapResult;
    }

    static std::int32_t releaseDirect(void* context, std::uint64_t offset, std::size_t bytes) {
        auto& self = *static_cast<Fixture*>(context);
        ++self.releaseCalls;
        self.lastReleased = offset;
        assert(bytes == self.lastBytes);
        return self.releaseResult;
    }

    GnmMemoryOps ops() { return {this, mapFlexible, allocateDirect, mapDirect, verifyGpuMapping, unmap, releaseDirect}; }
};

GnmMemoryRequest flexible(std::size_t bytes, std::size_t alignment = 256u) { return {GnmMemoryKind::Flexible, bytes, alignment, GnmDirectMemoryType::Onion}; }
GnmMemoryRequest direct(std::size_t bytes, std::size_t alignment = 256u) { return {GnmMemoryKind::Direct, bytes, alignment, GnmDirectMemoryType::Garlic}; }

}

int main() {
    Fixture basic;
    GnmMemoryLease basicLease(basic.ops());
    assert(basicLease.acquire(flexible(1920u * 1080u * 4u)) == GnmMemoryError::None);
    const auto basicView = basicLease.view();
    assert(basicLease.active() && basicView.cpuAddress == reinterpret_cast<void*>(basic.address) && basicView.gpuAddress == basic.address && basicView.requestedBytes == 1920u * 1080u * 4u && basicView.usableBytes == 0x7EC000u);
    assert(basic.flexibleCalls == 1 && basic.verifyCalls == 1 && basic.lastProtection == GnmCpuGpuReadWrite);
    assert(basicLease.acquire(flexible(4096)) == GnmMemoryError::AlreadyAllocated);
    assert(basicLease.release(false) == GnmMemoryError::GpuWorkPending && basic.unmapCalls == 0);
    assert(basicLease.release(true) == GnmMemoryError::None && basic.unmapCalls == 1 && basic.lastUnmapped == reinterpret_cast<void*>(basic.address) && !basicLease.active());
    assert(basicLease.release(true) == GnmMemoryError::NotAllocated);

    Fixture overAligned;
    overAligned.address = 0x10004000u;
    GnmMemoryLease alignedLease(overAligned.ops());
    assert(alignedLease.acquire(flexible(8192, 65536)) == GnmMemoryError::None);
    assert(overAligned.lastBytes == 65536 && alignedLease.view().gpuAddress == 0x10010000u && alignedLease.view().usableBytes == 16384);
    assert(alignedLease.release(true) == GnmMemoryError::None && overAligned.lastUnmapped == reinterpret_cast<void*>(overAligned.address));

    Fixture invalid;
    GnmMemoryLease invalidLease(invalid.ops());
    assert(invalidLease.acquire(flexible(0)) == GnmMemoryError::InvalidRequest);
    assert(invalidLease.acquire(flexible(64u * 1024u * 1024u + 1u)) == GnmMemoryError::InvalidRequest);
    assert(invalidLease.acquire(flexible(4096, 300)) == GnmMemoryError::InvalidRequest);
    assert(invalid.flexibleCalls == 0 && invalid.directAllocationCalls == 0);
    auto missingVerify = invalid.ops();
    missingVerify.verifyGpuMapping = nullptr;
    GnmMemoryLease missingVerifyLease(missingVerify);
    assert(missingVerifyLease.acquire(flexible(4096)) == GnmMemoryError::InvalidOps && invalid.flexibleCalls == 0);

    Fixture mapFailure;
    mapFailure.mapFlexibleResult = -1;
    GnmMemoryLease failedMapLease(mapFailure.ops());
    assert(failedMapLease.acquire(flexible(4096)) == GnmMemoryError::MappingFailed && !failedMapLease.active());
    assert(mapFailure.unmapCalls == 0);
    Fixture partialMap;
    partialMap.mapFlexibleResult = -1;
    partialMap.returnFlexiblePointerOnError = true;
    GnmMemoryLease partialMapLease(partialMap.ops());
    assert(partialMapLease.acquire(flexible(4096)) == GnmMemoryError::MappingFailed && partialMap.unmapCalls == 1 && !partialMapLease.active());
    Fixture failedCleanup;
    failedCleanup.mapFlexibleResult = -1;
    failedCleanup.returnFlexiblePointerOnError = true;
    failedCleanup.unmapResult = -1;
    GnmMemoryLease failedCleanupLease(failedCleanup.ops());
    assert(failedCleanupLease.acquire(flexible(4096)) == GnmMemoryError::CleanupIncomplete && failedCleanupLease.active() && !failedCleanupLease.view().cpuAddress);
    failedCleanup.unmapResult = 0;
    assert(failedCleanupLease.release(true) == GnmMemoryError::None && !failedCleanupLease.active());

    Fixture unaligned;
    unaligned.address = 0x1000001u;
    GnmMemoryLease unalignedLease(unaligned.ops());
    assert(unalignedLease.acquire(flexible(4096)) == GnmMemoryError::MappingUnverified && unaligned.unmapCalls == 1);
    Fixture highAddress;
    highAddress.address = (static_cast<std::uintptr_t>(1) << 48) - 0x4000u;
    GnmMemoryLease highAddressLease(highAddress.ops());
    assert(highAddressLease.acquire(flexible(32768)) == GnmMemoryError::MappingUnverified && highAddress.unmapCalls == 1);
    Fixture verifyFailure;
    verifyFailure.mappingVerified = false;
    GnmMemoryLease verifyFailureLease(verifyFailure.ops());
    assert(verifyFailureLease.acquire(flexible(4096)) == GnmMemoryError::MappingUnverified && verifyFailure.verifyCalls == 1 && verifyFailure.unmapCalls == 1);

    Fixture directSuccess;
    directSuccess.physical = 0;
    GnmMemoryLease directSuccessLease(directSuccess.ops());
    assert(directSuccessLease.acquire(direct(8192)) == GnmMemoryError::None && directSuccess.directAllocationCalls == 1 && directSuccess.directMapCalls == 1 && directSuccessLease.view().usableBytes == 16384);
    assert(directSuccessLease.release(true) == GnmMemoryError::None && directSuccess.unmapCalls == 1 && directSuccess.releaseCalls == 1 && directSuccess.lastReleased == 0);
    Fixture directMapFailure;
    directMapFailure.mapDirectResult = -1;
    GnmMemoryLease directMapFailureLease(directMapFailure.ops());
    assert(directMapFailureLease.acquire(direct(8192)) == GnmMemoryError::MappingFailed && directMapFailure.unmapCalls == 0 && directMapFailure.releaseCalls == 1);
    Fixture directPartialMap;
    directPartialMap.mapDirectResult = -1;
    directPartialMap.returnDirectPointerOnError = true;
    GnmMemoryLease directPartialMapLease(directPartialMap.ops());
    assert(directPartialMapLease.acquire(direct(8192)) == GnmMemoryError::MappingFailed && directPartialMap.unmapCalls == 1 && directPartialMap.releaseCalls == 1);
    Fixture directAllocFailure;
    directAllocFailure.allocateDirectResult = -1;
    directAllocFailure.returnPhysicalOnError = true;
    GnmMemoryLease directAllocFailureLease(directAllocFailure.ops());
    assert(directAllocFailureLease.acquire(direct(8192)) == GnmMemoryError::AllocationFailed && directAllocFailure.directMapCalls == 0 && directAllocFailure.releaseCalls == 1);
    Fixture directBadOffset;
    directBadOffset.physical = 1;
    GnmMemoryLease directBadOffsetLease(directBadOffset.ops());
    assert(directBadOffsetLease.acquire(direct(8192)) == GnmMemoryError::MappingUnverified && directBadOffset.directMapCalls == 0 && directBadOffset.releaseCalls == 1);

    Fixture unmapFailure;
    GnmMemoryLease unmapFailureLease(unmapFailure.ops());
    assert(unmapFailureLease.acquire(direct(8192)) == GnmMemoryError::None);
    unmapFailure.unmapResult = -1;
    assert(unmapFailureLease.release(true) == GnmMemoryError::UnmapFailed && unmapFailure.releaseCalls == 0 && unmapFailureLease.active());
    unmapFailure.unmapResult = 0;
    unmapFailure.releaseResult = -1;
    assert(unmapFailureLease.release(true) == GnmMemoryError::ReleaseFailed && unmapFailure.unmapCalls == 2 && unmapFailure.releaseCalls == 1 && unmapFailureLease.active() && !unmapFailureLease.view().cpuAddress);
    unmapFailure.releaseResult = 0;
    assert(unmapFailureLease.release(true) == GnmMemoryError::None && unmapFailure.unmapCalls == 2 && unmapFailure.releaseCalls == 2 && !unmapFailureLease.active());
}
