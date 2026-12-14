#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct GnmPreparedPresent;
struct GnmMemoryView;

struct GnmCompletionReadOps {
    void* context{};
    // Must check the entire CPU address range in the current process mapping.
    bool (*cpuReadable)(void*, const void*, std::size_t){};
    // Must perform one coherent, acquire-ordered 64-bit read. A split 32-bit read is insufficient.
    bool (*readAcquire64)(void*, const std::uint64_t*, std::uint64_t&){};
};

enum class GnmCompletionSampleError { None, InvalidRequest, Unreadable, ReadFailed, Unstable, Pending };

struct GnmCompletionSample {
    GnmCompletionSampleError error{GnmCompletionSampleError::InvalidRequest};
    std::uint64_t verifiedLabel{};
    explicit operator bool() const { return error == GnmCompletionSampleError::None; }
};

// The caller must hold the fence lease and have marked this submission attempted.
// This does not retire the ticket or release a lease.
// A matching label proves only that the GPU wrote this EOP value; the integrated prepareFlip tail follows it.
// It does not prove that the tail was consumed or that VideoOut scanout has retired.
GnmCompletionSample sampleGnmCompletion(const GnmPreparedPresent& prepared, const GnmMemoryView& fence, GnmCompletionReadOps reads);

}
