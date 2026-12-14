#include "platform/ps4/game/EarlyModuleInventory.hpp"

#include <orbis/libkernel.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cstdint>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Game::EarlyModuleInventory winshipping_ps4_early_module_inventory{};

namespace Winshipping::Ps4::Game {
namespace {

std::int32_t listModules(void*, std::uint32_t* output, std::size_t capacity, std::size_t& reported) {
    constexpr std::size_t RequestedBytes = EarlyModuleInventoryCapacity * sizeof(OrbisKernelModule);
    std::array<OrbisKernelModule, RequestedBytes> handles{};
    std::size_t available{};
    const std::int32_t result = sceKernelGetModuleList(handles.data(), RequestedBytes, &available);
    reported = available;
    if (result != 0) return result;
    for (std::size_t index = 0; index < std::min(capacity, available); ++index) output[index] = handles[index];
    return 0;
}

std::int32_t moduleInfo(void*, std::uint32_t handle, EarlyModuleEntry& output) {
    OrbisKernelModuleInfo info{};
    info.size = sizeof(info);
    const std::int32_t result = sceKernelGetModuleInfo(handle, &info);
    if (result != 0) return result;
    std::memcpy(output.name.data(), info.name, output.name.size());
    output.segmentCount = info.segmentCount;
    std::memcpy(output.fingerprint.data(), info.fingerprint, output.fingerprint.size());
    for (std::size_t index = 0; index < std::min(static_cast<std::size_t>(info.segmentCount), output.segments.size()); ++index) output.segments[index] = {reinterpret_cast<std::uint64_t>(info.segmentInfo[index].address), info.segmentInfo[index].size, info.segmentInfo[index].prot};
    return 0;
}

}

void captureNativeEarlyModuleInventory() noexcept { captureEarlyModuleInventory(winshipping_ps4_early_module_inventory, {nullptr, listModules, moduleInfo}); }

}
