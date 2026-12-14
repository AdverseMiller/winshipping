#include "platform/ps4/display/ingame/NativeIngameImportActivation.hpp"

#include "platform/ps4/display/ingame/NativeOneShotRelroInstall.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/memory/NativeKernelRead.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"

#include <orbis/libkernel.h>

#include <string>

namespace Winshipping::Ps4::Ingame {
namespace {

bool sameProcess(void*, const PassiveImportSnapshot& snapshot) {
    NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
    std::string error;
    const auto identity = Game::guardedExecutable(memory, error);
    return identity && identity->pid == snapshot.pid && identity->imageBase == snapshot.imageBase;
}

OneShotRelroResult install(void*, const PassiveImportSnapshot& snapshot) { return installNativeOneShotRelro(snapshot).transaction; }

bool installed(void*, const PassiveImportSnapshot& snapshot) noexcept {
    if (!snapshot.slot || (snapshot.slot & 7u) || !snapshot.callbackAddress) return false;
    std::uint64_t value{};
    if (readCurrentProcessSafely(snapshot.slot, &value, sizeof(value)) != 0 || value != snapshot.callbackAddress) return false;
    void* begin{};
    void* end{};
    std::int32_t protection{-1};
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(snapshot.slot), &begin, &end, &protection) != 0 || protection != ORBIS_KERNEL_PROT_CPU_READ) return false;
    const std::uint64_t first = reinterpret_cast<std::uint64_t>(begin);
    const std::uint64_t last = reinterpret_cast<std::uint64_t>(end);
    return last > first && last - first >= sizeof(value) && first <= snapshot.slot && snapshot.slot <= last - sizeof(value) && first == snapshot.slotRegion.begin && last == snapshot.slotRegion.end;
}

}

IngameImportInstallOps makeNativeIngameImportInstallOps() { return {nullptr, sameProcess, install, installed}; }

}
