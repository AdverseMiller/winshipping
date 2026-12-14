#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

constexpr std::uint32_t GnmCpuGpuReadWrite = 0x33u;
constexpr std::size_t GnmMemoryPageBytes = 0x4000u;

enum class GnmMemoryKind { Flexible, Direct };
enum class GnmDirectMemoryType : std::int32_t { Onion = 0, Garlic = 3 };

struct GnmMemoryRequest {
    GnmMemoryKind kind{GnmMemoryKind::Flexible};
    std::size_t bytes{};
    std::size_t alignment{GnmMemoryPageBytes};
    GnmDirectMemoryType directType{GnmDirectMemoryType::Onion};
};

struct GnmMemoryOps {
    // On failure, a non-null mapped pointer or changed direct offset must denote a resource owned by this lease and safe to clean up.
    // An adapter must leave those outputs untouched when the native API gives no reliable ownership signal.
    void* context{};
    std::int32_t (*mapFlexible)(void*, void**, std::size_t, std::uint32_t, std::uint32_t){};
    std::int32_t (*allocateDirect)(void*, std::size_t, std::size_t, GnmDirectMemoryType, std::uint64_t&){};
    std::int32_t (*mapDirect)(void*, void**, std::size_t, std::uint32_t, std::uint64_t, std::size_t){};
    bool (*verifyGpuMapping)(void*, void*, std::size_t, std::uint32_t){};
    std::int32_t (*unmap)(void*, void*, std::size_t){};
    std::int32_t (*releaseDirect)(void*, std::uint64_t, std::size_t){};
};

struct GnmMemoryView {
    void* cpuAddress{};
    std::uint64_t gpuAddress{};
    std::size_t requestedBytes{};
    std::size_t usableBytes{};
};

enum class GnmMemoryError {
    None,
    InvalidRequest,
    InvalidOps,
    AlreadyAllocated,
    AllocationFailed,
    MappingFailed,
    MappingUnverified,
    CleanupIncomplete,
    GpuWorkPending,
    LifetimePinned,
    NotAllocated,
    UnmapFailed,
    ReleaseFailed,
};

// VCFG classic/source/main.c alloc_flex_gpu/alloc_dm_range uses CPU/GPU RW 0x33 and retains raw VA for unmap:
// https://github.com/Melnikoff07/vcfg/blob/main/classic/source/main.c
// OpenOrbis declares the native allocation/map/unmap/release calls in include/orbis/libkernel.h:
// https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/master/include/orbis/libkernel.h
// This callback-backed lease does not itself establish cache coherence or GPU completion.
// It intentionally does not auto-unmap on destruction: the owner must retain it until all GPU work has retired.
class GnmMemoryLease {
public:
    explicit GnmMemoryLease(GnmMemoryOps ops) : ops_(ops) {}
    GnmMemoryLease(const GnmMemoryLease&) = delete;
    GnmMemoryLease& operator=(const GnmMemoryLease&) = delete;
    GnmMemoryLease(GnmMemoryLease&&) = delete;
    GnmMemoryLease& operator=(GnmMemoryLease&&) = delete;

    GnmMemoryError acquire(GnmMemoryRequest request);
    GnmMemoryError release(bool gpuWorkComplete);
    bool active() const { return state_ != State::Empty; }
    GnmMemoryView view() const { return ready_ ? view_ : GnmMemoryView{}; }
    bool mappedAs(GnmMemoryKind kind, GnmDirectMemoryType directType) const { return ready_ && request_.kind == kind && request_.directType == directType; }

private:
    enum class State { Empty, FlexibleMapped, DirectAllocated, DirectMapped };
    GnmMemoryError cleanupFailedAcquire(GnmMemoryError error);
    void reset();

    GnmMemoryOps ops_{};
    State state_{State::Empty};
    bool ready_{};
    void* rawAddress_{};
    std::uint64_t directOffset_{};
    std::size_t mapBytes_{};
    GnmMemoryView view_{};
    GnmMemoryRequest request_{};
};

}
