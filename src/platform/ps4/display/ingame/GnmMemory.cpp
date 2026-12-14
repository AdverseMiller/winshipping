#include "platform/ps4/display/ingame/GnmMemory.hpp"

#include <cstdint>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

static_assert(sizeof(std::uintptr_t) == sizeof(std::uint64_t));
constexpr std::size_t MaximumRequestedBytes = 64u * 1024u * 1024u;
constexpr std::size_t MaximumAlignment = 2u * 1024u * 1024u;
constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;
constexpr std::uint64_t InvalidDirectOffset = std::numeric_limits<std::uint64_t>::max();

bool powerOfTwo(std::size_t value) { return value && !(value & (value - 1u)); }

bool validRequest(const GnmMemoryRequest& request) {
    if (request.kind != GnmMemoryKind::Flexible && request.kind != GnmMemoryKind::Direct) return false;
    if (!request.bytes || request.bytes > MaximumRequestedBytes || request.alignment < 256u || request.alignment > MaximumAlignment || !powerOfTwo(request.alignment)) return false;
    if (request.directType != GnmDirectMemoryType::Onion && request.directType != GnmDirectMemoryType::Garlic) return false;
    return true;
}

bool validOps(const GnmMemoryOps& ops, GnmMemoryKind kind) {
    if (!ops.verifyGpuMapping || !ops.unmap) return false;
    if (kind == GnmMemoryKind::Flexible) return ops.mapFlexible != nullptr;
    return ops.allocateDirect && ops.mapDirect && ops.releaseDirect;
}

std::size_t roundUp(std::size_t value, std::size_t alignment) { return (value + alignment - 1u) & ~(alignment - 1u); }

bool validGpuRange(std::uintptr_t address, std::size_t bytes) { return address >= 0x10000u && address < MaximumGpuAddress && bytes && bytes <= MaximumGpuAddress - address; }

}

void GnmMemoryLease::reset() {
    state_ = State::Empty;
    ready_ = false;
    rawAddress_ = nullptr;
    directOffset_ = 0;
    mapBytes_ = 0;
    view_ = {};
    request_ = {};
}

GnmMemoryError GnmMemoryLease::cleanupFailedAcquire(GnmMemoryError error) { return release(true) == GnmMemoryError::None ? error : GnmMemoryError::CleanupIncomplete; }

GnmMemoryError GnmMemoryLease::acquire(GnmMemoryRequest request) {
    if (active()) return GnmMemoryError::AlreadyAllocated;
    if (!validRequest(request)) return GnmMemoryError::InvalidRequest;
    if (!validOps(ops_, request.kind)) return GnmMemoryError::InvalidOps;
    const std::size_t usableBytes = roundUp(request.bytes, GnmMemoryPageBytes);
    const std::size_t alignment = request.alignment < GnmMemoryPageBytes ? GnmMemoryPageBytes : request.alignment;
    const std::size_t mapBytes = usableBytes + alignment - GnmMemoryPageBytes;
    void* raw = nullptr;
    if (request.kind == GnmMemoryKind::Flexible) {
        const std::int32_t result = ops_.mapFlexible(ops_.context, &raw, mapBytes, GnmCpuGpuReadWrite, 0);
        if (raw) {
            rawAddress_ = raw;
            mapBytes_ = mapBytes;
            state_ = State::FlexibleMapped;
        }
        if (result != 0 || !raw) return active() ? cleanupFailedAcquire(GnmMemoryError::MappingFailed) : GnmMemoryError::MappingFailed;
    } else {
        std::uint64_t offset = InvalidDirectOffset;
        const std::int32_t allocated = ops_.allocateDirect(ops_.context, usableBytes, alignment, request.directType, offset);
        if (offset != InvalidDirectOffset) {
            directOffset_ = offset;
            mapBytes_ = usableBytes;
            state_ = State::DirectAllocated;
        }
        if (allocated != 0 || offset == InvalidDirectOffset) return active() ? cleanupFailedAcquire(GnmMemoryError::AllocationFailed) : GnmMemoryError::AllocationFailed;
        if (offset & (alignment - 1u)) return cleanupFailedAcquire(GnmMemoryError::MappingUnverified);
        const std::int32_t mapped = ops_.mapDirect(ops_.context, &raw, mapBytes_, GnmCpuGpuReadWrite, offset, alignment);
        if (raw) {
            rawAddress_ = raw;
            state_ = State::DirectMapped;
        }
        if (mapped != 0 || !raw) return cleanupFailedAcquire(GnmMemoryError::MappingFailed);
    }
    const auto rawValue = reinterpret_cast<std::uintptr_t>(raw);
    if ((rawValue & (GnmMemoryPageBytes - 1u)) || rawValue > std::numeric_limits<std::uintptr_t>::max() - (alignment - 1u)) return cleanupFailedAcquire(GnmMemoryError::MappingUnverified);
    const auto aligned = roundUp(rawValue, alignment);
    if (aligned < rawValue || aligned - rawValue > mapBytes_ || usableBytes > mapBytes_ - (aligned - rawValue) || !validGpuRange(aligned, usableBytes)) return cleanupFailedAcquire(GnmMemoryError::MappingUnverified);
    if (request.kind == GnmMemoryKind::Direct && aligned != rawValue) return cleanupFailedAcquire(GnmMemoryError::MappingUnverified);
    if (!ops_.verifyGpuMapping(ops_.context, raw, mapBytes_, GnmCpuGpuReadWrite)) return cleanupFailedAcquire(GnmMemoryError::MappingUnverified);
    view_ = {reinterpret_cast<void*>(aligned), static_cast<std::uint64_t>(aligned), request.bytes, usableBytes};
    request_ = request;
    ready_ = true;
    return GnmMemoryError::None;
}

GnmMemoryError GnmMemoryLease::release(bool gpuWorkComplete) {
    if (!active()) return GnmMemoryError::NotAllocated;
    if (!gpuWorkComplete) return GnmMemoryError::GpuWorkPending;
    if (state_ == State::FlexibleMapped || state_ == State::DirectMapped) {
        if (ops_.unmap(ops_.context, rawAddress_, mapBytes_) != 0) return GnmMemoryError::UnmapFailed;
        ready_ = false;
        view_ = {};
        request_ = {};
        rawAddress_ = nullptr;
        if (state_ == State::FlexibleMapped) { reset(); return GnmMemoryError::None; }
        state_ = State::DirectAllocated;
    }
    if (state_ == State::DirectAllocated) {
        if (ops_.releaseDirect(ops_.context, directOffset_, mapBytes_) != 0) return GnmMemoryError::ReleaseFailed;
        reset();
        return GnmMemoryError::None;
    }
    return GnmMemoryError::NotAllocated;
}

}
