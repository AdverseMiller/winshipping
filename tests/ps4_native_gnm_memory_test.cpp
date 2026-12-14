#include "platform/ps4/display/ingame/NativeGnmMemory.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <sys/types.h>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct Fixture {
    std::uintptr_t address{0x10000000u};
    std::size_t poolBytes{8ull * 1024ull * 1024ull * 1024ull};
    std::size_t mappedBytes{};
    off_t directOffset{0x200000};
    std::int32_t mapResult{};
    std::int32_t allocationResult{};
    std::int32_t queryResult{};
    std::int32_t unmapResult{};
    std::int32_t releaseResult{};
    std::int32_t protection{static_cast<std::int32_t>(GnmCpuGpuReadWrite)};
    bool pointerOnMapFailure{};
    bool offsetOnAllocationFailure{};
    bool splitMapping{};
    bool mappingGap{};
    unsigned flexibleCalls{};
    unsigned allocationCalls{};
    unsigned directMapCalls{};
    unsigned queryCalls{};
    unsigned unmapCalls{};
    unsigned releaseCalls{};
};

Fixture* current{};

GnmMemoryRequest flexible(std::size_t bytes) { return {GnmMemoryKind::Flexible, bytes, GnmMemoryPageBytes, GnmDirectMemoryType::Onion}; }
GnmMemoryRequest direct(std::size_t bytes) { return {GnmMemoryKind::Direct, bytes, GnmMemoryPageBytes, GnmDirectMemoryType::Garlic}; }

}

extern "C" std::int32_t sceKernelMapFlexibleMemory(void** output, std::size_t bytes, std::int32_t protection, int flags) {
    assert(current && output && bytes && protection == static_cast<std::int32_t>(GnmCpuGpuReadWrite) && flags == 0);
    ++current->flexibleCalls;
    current->mappedBytes = bytes;
    if (current->mapResult == 0 || current->pointerOnMapFailure) *output = reinterpret_cast<void*>(current->address);
    return current->mapResult;
}

extern "C" std::int32_t sceKernelAllocateDirectMemory(off_t start, off_t end, std::size_t bytes, std::size_t alignment, std::int32_t type, off_t* output) {
    assert(current && start == 0 && end == static_cast<off_t>(current->poolBytes) && bytes && alignment == GnmMemoryPageBytes && type == static_cast<std::int32_t>(GnmDirectMemoryType::Garlic) && output);
    ++current->allocationCalls;
    if (current->allocationResult == 0 || current->offsetOnAllocationFailure) *output = current->directOffset;
    return current->allocationResult;
}

extern "C" std::int32_t sceKernelMapDirectMemory(void** output, std::size_t bytes, std::int32_t protection, std::int32_t flags, off_t offset, std::size_t alignment) {
    assert(current && output && bytes && protection == static_cast<std::int32_t>(GnmCpuGpuReadWrite) && flags == 0 && offset == current->directOffset && alignment == GnmMemoryPageBytes);
    ++current->directMapCalls;
    current->mappedBytes = bytes;
    if (current->mapResult == 0 || current->pointerOnMapFailure) *output = reinterpret_cast<void*>(current->address);
    return current->mapResult;
}

extern "C" std::int32_t sceKernelQueryMemoryProtection(void* address, void** begin, void** end, std::int32_t* protection) {
    assert(current && begin && end && protection);
    ++current->queryCalls;
    if (current->queryResult != 0) return current->queryResult;
    const std::uintptr_t requested = reinterpret_cast<std::uintptr_t>(address);
    const std::uintptr_t boundary = current->address + (current->mappedBytes / GnmMemoryPageBytes / 2u) * GnmMemoryPageBytes;
    if (current->splitMapping && requested >= boundary) {
        *begin = reinterpret_cast<void*>(current->mappingGap ? boundary + GnmMemoryPageBytes : boundary);
        *end = reinterpret_cast<void*>(current->address + current->mappedBytes);
    } else {
        *begin = reinterpret_cast<void*>(current->address);
        *end = reinterpret_cast<void*>(current->splitMapping ? boundary : current->address + current->mappedBytes);
    }
    *protection = current->protection;
    return 0;
}

extern "C" std::int32_t sceKernelMunmap(void* address, std::size_t bytes) {
    assert(current && address == reinterpret_cast<void*>(current->address) && bytes == current->mappedBytes);
    ++current->unmapCalls;
    return current->unmapResult;
}

extern "C" std::int32_t sceKernelReleaseDirectMemory(off_t offset, std::size_t bytes) {
    assert(current && offset == current->directOffset && bytes == current->mappedBytes);
    ++current->releaseCalls;
    return current->releaseResult;
}

extern "C" std::size_t sceKernelGetDirectMemorySize() { assert(current); return current->poolBytes; }

int main() {
    Fixture flex;
    current = &flex;
    GnmMemoryLease flexibleLease(makeNativeGnmMemoryOps());
    assert(flexibleLease.acquire(flexible(4096u)) == GnmMemoryError::None);
    assert(flex.flexibleCalls == 1u && flex.queryCalls == 1u && flexibleLease.view().gpuAddress == flex.address);
    assert(flexibleLease.release(true) == GnmMemoryError::None && flex.unmapCalls == 1u);

    Fixture split;
    split.splitMapping = true;
    current = &split;
    GnmMemoryLease splitLease(makeNativeGnmMemoryOps());
    assert(splitLease.acquire(flexible(32768u)) == GnmMemoryError::None);
    assert(split.queryCalls == 2u);
    assert(splitLease.release(true) == GnmMemoryError::None);

    Fixture cpuOnly;
    cpuOnly.protection = 0x03;
    current = &cpuOnly;
    GnmMemoryLease cpuOnlyLease(makeNativeGnmMemoryOps());
    assert(cpuOnlyLease.acquire(flexible(4096u)) == GnmMemoryError::MappingUnverified);
    assert(cpuOnly.queryCalls == 1u && cpuOnly.unmapCalls == 1u && !cpuOnlyLease.active());

    Fixture gap;
    gap.splitMapping = true;
    gap.mappingGap = true;
    current = &gap;
    GnmMemoryLease gapLease(makeNativeGnmMemoryOps());
    assert(gapLease.acquire(flexible(32768u)) == GnmMemoryError::MappingUnverified);
    assert(gap.queryCalls == 2u && gap.unmapCalls == 1u);

    Fixture failedMap;
    failedMap.mapResult = -7;
    failedMap.pointerOnMapFailure = true;
    current = &failedMap;
    GnmMemoryLease failedMapLease(makeNativeGnmMemoryOps());
    assert(failedMapLease.acquire(flexible(4096u)) == GnmMemoryError::MappingFailed);
    assert(!failedMapLease.active() && failedMap.unmapCalls == 0u);

    Fixture dm;
    current = &dm;
    GnmMemoryLease directLease(makeNativeGnmMemoryOps());
    assert(directLease.acquire(direct(4096u)) == GnmMemoryError::None);
    assert(dm.allocationCalls == 1u && dm.directMapCalls == 1u && dm.queryCalls == 1u);
    assert(directLease.release(true) == GnmMemoryError::None && dm.unmapCalls == 1u && dm.releaseCalls == 1u);

    Fixture retained;
    current = &retained;
    GnmMemoryLease retainedLease(makeNativeGnmMemoryOps());
    assert(retainedLease.acquire(direct(4096u)) == GnmMemoryError::None);
    retained.unmapResult = -3;
    assert(retainedLease.release(true) == GnmMemoryError::UnmapFailed && retainedLease.active() && retained.releaseCalls == 0u);
    retained.unmapResult = 0;
    retained.releaseResult = -4;
    assert(retainedLease.release(true) == GnmMemoryError::ReleaseFailed && retainedLease.active() && retained.unmapCalls == 2u);
    retained.releaseResult = 0;
    assert(retainedLease.release(true) == GnmMemoryError::None && retained.releaseCalls == 2u && !retainedLease.active());

    Fixture failedAllocation;
    failedAllocation.allocationResult = -9;
    failedAllocation.offsetOnAllocationFailure = true;
    current = &failedAllocation;
    GnmMemoryLease failedAllocationLease(makeNativeGnmMemoryOps());
    assert(failedAllocationLease.acquire(direct(4096u)) == GnmMemoryError::AllocationFailed);
    assert(!failedAllocationLease.active() && failedAllocation.directMapCalls == 0u && failedAllocation.releaseCalls == 0u);

    Fixture failedDirectMap;
    failedDirectMap.mapResult = -8;
    failedDirectMap.pointerOnMapFailure = true;
    current = &failedDirectMap;
    GnmMemoryLease failedDirectMapLease(makeNativeGnmMemoryOps());
    assert(failedDirectMapLease.acquire(direct(4096u)) == GnmMemoryError::MappingFailed);
    assert(failedDirectMap.unmapCalls == 0u && failedDirectMap.releaseCalls == 1u);

    Fixture noPool;
    noPool.poolBytes = 0;
    current = &noPool;
    GnmMemoryLease noPoolLease(makeNativeGnmMemoryOps());
    assert(noPoolLease.acquire(direct(4096u)) == GnmMemoryError::AllocationFailed);
    assert(noPool.allocationCalls == 0u);
}
