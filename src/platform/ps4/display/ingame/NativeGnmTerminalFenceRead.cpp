#include "platform/ps4/display/ingame/NativeGnmTerminalFence.hpp"

#include <orbis/libkernel.h>

#include <cstdint>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uintptr_t MaximumGpuAddress = 1ull << 48;

bool cpuReadable(void*, const std::uint32_t* address, std::size_t bytes) {
    const std::uintptr_t point = reinterpret_cast<std::uintptr_t>(address);
    if (!address || bytes != sizeof(std::uint32_t) || point < 0x10000u || point >= MaximumGpuAddress || (point & 3u) || bytes > MaximumGpuAddress - point) return false;
    void* mappedBegin{};
    void* mappedEnd{};
    std::int32_t protection{};
    if (sceKernelQueryMemoryProtection(const_cast<std::uint32_t*>(address), &mappedBegin, &mappedEnd, &protection) != 0) return false;
    const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(mappedBegin);
    const std::uintptr_t last = reinterpret_cast<std::uintptr_t>(mappedEnd);
    return first <= point && last >= point + bytes && protection == static_cast<std::int32_t>(GnmCpuGpuReadWrite);
}

bool readAcquire32(void*, const std::uint32_t* address, std::uint32_t& output) {
    const std::uintptr_t point = reinterpret_cast<std::uintptr_t>(address);
    if (!address || point < 0x10000u || point >= MaximumGpuAddress || (point & 3u)) return false;
    output = __atomic_load_n(address, __ATOMIC_ACQUIRE);
    return true;
}

}

NativeGnmTerminalReadOps makeNativeGnmTerminalReadOps() { return {nullptr, cpuReadable, readAcquire32}; }

}
