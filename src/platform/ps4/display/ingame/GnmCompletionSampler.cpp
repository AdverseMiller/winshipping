#include "platform/ps4/display/ingame/GnmCompletionSampler.hpp"
#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"

#include <cstdint>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;
constexpr std::size_t FenceBytes = 16u;

bool validFence(const GnmPreparedPresent& prepared, const GnmMemoryView& fence) {
    const std::uint64_t gpu = fence.gpuAddress;
    const std::uintptr_t cpu = reinterpret_cast<std::uintptr_t>(fence.cpuAddress);
    if (!prepared.ticket.generation || !prepared.ticket.sequence || prepared.ticket.slot >= 8u || !prepared.resourceAddresses[3] || !fence.cpuAddress || gpu != prepared.resourceAddresses[3]) return false;
    if (gpu < 0x10000u || gpu >= MaximumGpuAddress || (gpu & 7u) || fence.requestedBytes < FenceBytes || fence.usableBytes < fence.requestedBytes || fence.usableBytes > MaximumGpuAddress - gpu) return false;
    return cpu >= 0x10000u && !(cpu & 7u) && fence.usableBytes <= std::numeric_limits<std::uintptr_t>::max() - cpu;
}

}

GnmCompletionSample sampleGnmCompletion(const GnmPreparedPresent& prepared, const GnmMemoryView& fence, GnmCompletionReadOps reads) {
    if (!reads.cpuReadable || !reads.readAcquire64 || !validFence(prepared, fence)) return {GnmCompletionSampleError::InvalidRequest, 0u};
    const auto* address = static_cast<const std::uint64_t*>(fence.cpuAddress);
    if (!reads.cpuReadable(reads.context, address, sizeof(std::uint64_t))) return {GnmCompletionSampleError::Unreadable, 0u};
    std::uint64_t first{};
    std::uint64_t second{};
    if (!reads.readAcquire64(reads.context, address, first) || !reads.readAcquire64(reads.context, address, second)) return {GnmCompletionSampleError::ReadFailed, 0u};
    if (!reads.cpuReadable(reads.context, address, sizeof(std::uint64_t))) return {GnmCompletionSampleError::Unreadable, 0u};
    if (first != second) return {GnmCompletionSampleError::Unstable, 0u};
    if (second != prepared.ticket.completionValue()) return {GnmCompletionSampleError::Pending, 0u};
    return {GnmCompletionSampleError::None, second};
}

}
