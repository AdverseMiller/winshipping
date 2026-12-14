#include "platform/ps4/display/ingame/NativeGnmSubmitReads.hpp"

#include "platform/ps4/memory/NativeKernelRead.hpp"

#include <orbis/libkernel.h>

#include <algorithm>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uintptr_t MaximumUserAddress = static_cast<std::uintptr_t>(1ull << 48);
constexpr std::size_t MaximumProtectionRegions = 4096u;
constexpr std::size_t MaximumProtectedReadBytes = 65536u;

bool validRange(const void* source, std::size_t bytes, std::size_t maximumBytes) {
    const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(source);
    return first >= 0x10000u && first < MaximumUserAddress && bytes && bytes <= maximumBytes && bytes <= MaximumUserAddress - first;
}

bool protectedRead(void*, const void* source, void* destination, std::size_t bytes) {
    if (!destination || !validRange(source, bytes, MaximumProtectedReadBytes)) return false;
    return readCurrentProcessSafely(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(source)), destination, bytes) == 0;
}

bool readableCommand(void*, const void* source, std::size_t bytes) {
    if (!validRange(source, bytes, MaximumIntegratedCommandBytes)) return false;
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(source) + bytes;
    std::uintptr_t cursor = reinterpret_cast<std::uintptr_t>(source);
    for (std::size_t regions = 0; cursor < end; ++regions) {
        if (regions >= MaximumProtectionRegions) return false;
        void* mappedBegin = nullptr;
        void* mappedEnd = nullptr;
        std::int32_t protection = 0;
        if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(cursor), &mappedBegin, &mappedEnd, &protection) != 0) return false;
        const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(mappedBegin);
        const std::uintptr_t last = reinterpret_cast<std::uintptr_t>(mappedEnd);
        if (first > cursor || last <= cursor || last > MaximumUserAddress || (protection & ORBIS_KERNEL_PROT_CPU_READ) != ORBIS_KERNEL_PROT_CPU_READ) return false;
        cursor = std::min(last, end);
    }
    return true;
}

}

GnmSubmitReadOps makeNativeGnmSubmitReadOps() { return {nullptr, protectedRead, readableCommand}; }

}
