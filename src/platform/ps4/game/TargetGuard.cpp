#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/game/ExecutableGuardCadence.hpp"

#include "platform/ps4/Offsets.hpp"

#include <GoldHEN.h>
#include <orbis/libkernel.h>

#include <array>
#include <cstddef>
#include <cstring>

namespace Winshipping::Ps4::Game {
namespace {

bool matchingProcess(const proc_info& info, bool checkVersion) {
    return info.pid > 0 && std::memcmp(info.name, "eboot.bin", 10) == 0 && std::memcmp(info.titleid, "CUSA07022", 9) == 0 && info.titleid[9] == '\0' && (!checkVersion || (std::memcmp(info.version, "05.28", 5) == 0 && info.version[5] == '\0'));
}

std::uint64_t executableBase() {
    constexpr std::size_t ModuleListArgument = 1024u;
    std::array<OrbisKernelModule, ModuleListArgument> handles{};
    std::size_t available{};
    if (sceKernelGetModuleList(handles.data(), ModuleListArgument, &available) != 0 || available > handles.size()) return 0;
    std::uint64_t base{};
    for (std::size_t index = 0; index < available; ++index) {
        OrbisKernelModuleInfo module{};
        module.size = sizeof(module);
        if (sceKernelGetModuleInfo(handles[index], &module) != 0 || std::memcmp(module.name, "eboot.bin", 10) != 0) continue;
        if (base || module.segmentCount == 0 || module.segmentCount > 4) return 0;
        base = reinterpret_cast<std::uint64_t>(module.segmentInfo[0].address);
    }
    return base >= 0x10000 && (base & 0xFFF) == 0 ? base : 0;
}

bool matchingBuild(ProcessMemory& memory, std::uint64_t imageBase, std::string& error) {
    std::array<std::uint8_t, 96> bytes{};
    if (memory.read(imageBase + Offsets::BuildStringRva, MutableBytes{bytes}) != 0) { error = "PS4 build string is unreadable"; return false; }
    std::string observed;
    for (std::size_t index = 0; index + 1 < bytes.size(); index += 2) {
        if (bytes[index] == 0 && bytes[index + 1] == 0) break;
        if (bytes[index + 1] != 0 || bytes[index] < 0x20 || bytes[index] > 0x7e) { error = "PS4 build string has unexpected encoding"; return false; }
        observed.push_back(static_cast<char>(bytes[index]));
    }
    if (observed != Offsets::BuildString) { error = "wrong PS4 internal build"; return false; }
    return true;
}

}

std::optional<ExecutableIdentity> guardedExecutable(ProcessMemory& memory, std::string& error) {
    const auto identity = quickExecutable(error);
    if (!identity) return std::nullopt;
    const std::uint64_t imageBase = executableBase();
    if (!imageBase || identity->imageBase != imageBase) { error = "eboot module base is unavailable or differs from GoldHEN process info"; return std::nullopt; }
    if (!matchingBuild(memory, imageBase, error)) return std::nullopt;
    return identity;
}

std::optional<ExecutableIdentity> quickExecutable(std::string& error) {
    proc_info info{};
    if (sys_sdk_proc_info(&info) != 0 || !matchingProcess(info, true)) { error = "wrong process, title, or package"; return std::nullopt; }
    if (info.base_address < 0x10000 || (info.base_address & 0xFFF) != 0) { error = "GoldHEN process info has an invalid executable base"; return std::nullopt; }
    return ExecutableIdentity{info.pid, info.base_address};
}

std::optional<ExecutableIdentity> titleExecutable(std::string& error) {
    proc_info info{};
    if (sys_sdk_proc_info(&info) != 0 || !matchingProcess(info, false)) { error = "wrong process or title"; return std::nullopt; }
    if (info.base_address < 0x10000 || (info.base_address & 0xFFF) != 0) { error = "GoldHEN process info has an invalid executable base"; return std::nullopt; }
    return ExecutableIdentity{info.pid, info.base_address};
}

std::optional<TargetIdentity> guardedTarget(ProcessMemory& memory, std::string& error) {
    const auto executable = guardedExecutable(memory, error);
    if (!executable) return std::nullopt;
    const auto world = probeWorld(memory, executable->imageBase, error);
    if (!world) return std::nullopt;
    return TargetIdentity{executable->pid, executable->imageBase, *world};
}

bool targetStillCurrent(ProcessMemory& memory, const TargetIdentity& target, std::string& error, ExecutableGuardCadence* cadence) {
    const auto executable = cadence ? cadence->check(ExecutableGuardCadence::Clock::now(), error) : guardedExecutable(memory, error);
    if (!executable || executable->pid != target.pid || executable->imageBase != target.imageBase) { error = "process identity, executable base, or build changed"; return false; }
    const auto world = probeWorld(memory, target.imageBase, error);
    if (!world) return false;
    if (world->world != target.world.world || world->gameState != target.world.gameState) { error = "world or GameState changed"; return false; }
    return true;
}

}
