#include "platform/ps4/display/ingame/NativeGnmMemory.hpp"

#include <orbis/libkernel.h>

#include <algorithm>
#include <cstdint>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;
constexpr std::size_t MaximumProtectionRegions = 4096u;

bool validMapLength(std::size_t bytes) { return bytes && !(bytes & (GnmMemoryPageBytes - 1u)) && bytes <= 64u * 1024u * 1024u + 2u * 1024u * 1024u; }

std::int32_t mapFlexible(void*, void** output, std::size_t bytes, std::uint32_t protection, std::uint32_t flags) {
    if (!output || !validMapLength(bytes) || protection != GnmCpuGpuReadWrite || flags) return -1;
    void* mapped = nullptr;
    const std::int32_t result = sceKernelMapFlexibleMemory(&mapped, bytes, static_cast<std::int32_t>(protection), 0);
    if (result != 0 || !mapped) return result != 0 ? result : -1;
    *output = mapped;
    return 0;
}

std::int32_t allocateDirect(void*, std::size_t bytes, std::size_t alignment, GnmDirectMemoryType type, std::uint64_t& offset) {
    if (!validMapLength(bytes) || alignment < GnmMemoryPageBytes || (alignment & (alignment - 1u)) || (type != GnmDirectMemoryType::Onion && type != GnmDirectMemoryType::Garlic)) return -1;
    const std::size_t poolBytes = sceKernelGetDirectMemorySize();
    if (poolBytes < bytes || poolBytes > static_cast<std::size_t>(std::numeric_limits<off_t>::max())) return -1;
    off_t allocated = -1;
    const std::int32_t result = sceKernelAllocateDirectMemory(0, static_cast<off_t>(poolBytes), bytes, alignment, static_cast<std::int32_t>(type), &allocated);
    if (result != 0 || allocated < 0 || static_cast<std::uint64_t>(allocated) > poolBytes - bytes) return result != 0 ? result : -1;
    offset = static_cast<std::uint64_t>(allocated);
    return 0;
}

std::int32_t mapDirect(void*, void** output, std::size_t bytes, std::uint32_t protection, std::uint64_t offset, std::size_t alignment) {
    if (!output || !validMapLength(bytes) || protection != GnmCpuGpuReadWrite || offset > static_cast<std::uint64_t>(std::numeric_limits<off_t>::max()) || alignment < GnmMemoryPageBytes || (alignment & (alignment - 1u))) return -1;
    void* mapped = nullptr;
    const std::int32_t result = sceKernelMapDirectMemory(&mapped, bytes, static_cast<std::int32_t>(protection), 0, static_cast<off_t>(offset), alignment);
    if (result != 0 || !mapped) return result != 0 ? result : -1;
    *output = mapped;
    return 0;
}

bool verifyGpuMapping(void*, void* address, std::size_t bytes, std::uint32_t protection) {
    const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(address);
    if (!address || !validMapLength(bytes) || protection != GnmCpuGpuReadWrite || (begin & (GnmMemoryPageBytes - 1u)) || begin >= MaximumGpuAddress || bytes > MaximumGpuAddress - begin) return false;
    const std::uintptr_t end = begin + bytes;
    std::uintptr_t cursor = begin;
    for (std::size_t regions = 0; cursor < end; ++regions) {
        if (regions >= MaximumProtectionRegions) return false;
        void* mappedBegin = nullptr;
        void* mappedEnd = nullptr;
        std::int32_t actualProtection = 0;
        if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(cursor), &mappedBegin, &mappedEnd, &actualProtection) != 0) return false;
        const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(mappedBegin);
        const std::uintptr_t last = reinterpret_cast<std::uintptr_t>(mappedEnd);
        if (first > cursor || last <= cursor || actualProtection != static_cast<std::int32_t>(protection)) return false;
        cursor = std::min(last, end);
    }
    return true;
}

std::int32_t unmap(void*, void* address, std::size_t bytes) {
    if (!address || !validMapLength(bytes)) return -1;
    return sceKernelMunmap(address, bytes);
}

std::int32_t releaseDirect(void*, std::uint64_t offset, std::size_t bytes) {
    if (!validMapLength(bytes) || offset > static_cast<std::uint64_t>(std::numeric_limits<off_t>::max())) return -1;
    return sceKernelReleaseDirectMemory(static_cast<off_t>(offset), bytes);
}

}

GnmMemoryOps makeNativeGnmMemoryOps() { return {nullptr, mapFlexible, allocateDirect, mapDirect, verifyGpuMapping, unmap, releaseDirect}; }

}
