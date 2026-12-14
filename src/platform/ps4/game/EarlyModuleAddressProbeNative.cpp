#include "platform/ps4/game/EarlyModuleAddressProbe.hpp"

#include "platform/ps4/display/ingame/NativePassiveVideoOutCallback.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/memory/NativeKernelRead.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"

#include <orbis/libkernel.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Game::EarlyModuleAddressProbe winshipping_ps4_early_module_address_probe{};

namespace Winshipping::Ps4::Game {
namespace {

constexpr std::uint64_t MaximumUserAddress = 1ull << 48;
constexpr std::uint32_t Read = 1u;
constexpr std::uint32_t Execute = 4u;

struct ImportAddressSpec {
    std::uint64_t thunkRva;
    std::uint64_t slotRva;
};

ImportAddressSpec specification(EarlyModuleAddressKind kind) {
    switch (kind) {
        case EarlyModuleAddressKind::VideoOutRegister: return {0x0D3859A0u, 0x10CAEAC8u};
        case EarlyModuleAddressKind::GnmSubmitAndFlip: return {0x0D38D620u, 0x10CB2908u};
        case EarlyModuleAddressKind::CallbackVideoOutRegister: return {};
    }
    return {};
}

bool validAddress(std::uint64_t address) { return address >= 0x10000u && address < MaximumUserAddress; }

bool queryRegion(std::uint64_t address, std::size_t bytes, std::uint32_t expectedProtection, std::uint64_t& begin, std::uint64_t& end, std::int32_t& protection) {
    if (!validAddress(address) || bytes > MaximumUserAddress - address) return false;
    void* mappedBegin{};
    void* mappedEnd{};
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(address), &mappedBegin, &mappedEnd, &protection) != 0) return false;
    begin = reinterpret_cast<std::uint64_t>(mappedBegin);
    end = reinterpret_cast<std::uint64_t>(mappedEnd);
    return validAddress(begin) && begin <= address && address + bytes <= end && end <= MaximumUserAddress && protection == static_cast<std::int32_t>(expectedProtection);
}

std::int32_t prepareImportAddress(void*, EarlyModuleAddressKind kind, EarlyModuleAddressEntry& output) {
    NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
    std::string error;
    const auto executable = guardedExecutable(memory, error);
    if (!executable) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::IdentityRejected);
    output.pid = executable->pid;
    output.imageBase = executable->imageBase;
    if (kind == EarlyModuleAddressKind::CallbackVideoOutRegister) {
        output.target = reinterpret_cast<std::uint64_t>(&winshipping_ps4_passive_videoout_register);
        if (!validAddress(output.target)) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::InvalidAddress);
    } else {
        const ImportAddressSpec spec = specification(kind);
        if (!spec.thunkRva || !spec.slotRva || spec.thunkRva >= MaximumUserAddress - output.imageBase || spec.slotRva >= MaximumUserAddress - output.imageBase) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::InvalidAddress);
        output.thunk = output.imageBase + spec.thunkRva;
        output.slot = output.imageBase + spec.slotRva;
        if (!validAddress(output.thunk) || !validAddress(output.slot) || (output.slot & 7u)) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::InvalidAddress);
        std::uint64_t begin{};
        std::uint64_t end{};
        std::int32_t protection{};
        if (!queryRegion(output.thunk, 16u, Read | Execute, begin, end, protection)) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::ThunkRegionRejected);
        if (!queryRegion(output.slot, sizeof(output.target), Read, begin, end, protection)) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::SlotRegionRejected);
        std::array<std::uint8_t, 16> thunk{};
        if (readCurrentProcessSafely(output.thunk, thunk.data(), thunk.size()) != 0) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::ThunkReadRejected);
        if (thunk[0] != 0xFF || thunk[1] != 0x25) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::ThunkMismatch);
        for (std::size_t index = 6u; index < thunk.size(); ++index) {
            if (thunk[index] != 0xCC) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::ThunkMismatch);
        }
        std::int32_t displacement{};
        std::memcpy(&displacement, thunk.data() + 2, sizeof(displacement));
        if (static_cast<std::int64_t>(output.thunk) + 6 + static_cast<std::int64_t>(displacement) != static_cast<std::int64_t>(output.slot)) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::ThunkMismatch);
        if (readCurrentProcessSafely(output.slot, &output.target, sizeof(output.target)) != 0) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::SlotReadRejected);
    }
    if (!queryRegion(output.target, 1u, Read | Execute, output.targetRegionBegin, output.targetRegionEnd, output.targetRegionProtection)) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::TargetRegionRejected);
    const auto finalIdentity = quickExecutable(error);
    if (!finalIdentity || finalIdentity->pid != output.pid || finalIdentity->imageBase != output.imageBase) return static_cast<std::int32_t>(EarlyModuleAddressPreflight::FinalIdentityChanged);
    return 0;
}

std::int32_t extendedInfo(void*, std::uint64_t address, std::uint32_t flags, Ingame::KernelModuleInfoExAbi& output) { return winshippingKernelGetModuleInfoFromAddr(reinterpret_cast<void*>(address), flags, &output); }

std::int32_t standardInfo(void*, std::int32_t handle, EarlyModuleEntry& output) {
    OrbisKernelModuleInfo info{};
    info.size = sizeof(info);
    const std::int32_t result = sceKernelGetModuleInfo(static_cast<OrbisKernelModule>(handle), &info);
    if (result != 0) return result;
    std::memcpy(output.name.data(), info.name, output.name.size());
    output.segmentCount = info.segmentCount;
    std::memcpy(output.fingerprint.data(), info.fingerprint, output.fingerprint.size());
    for (std::size_t index = 0; index < std::min(static_cast<std::size_t>(info.segmentCount), output.segments.size()); ++index) output.segments[index] = {reinterpret_cast<std::uint64_t>(info.segmentInfo[index].address), info.segmentInfo[index].size, info.segmentInfo[index].prot};
    return 0;
}

}

void captureNativeEarlyModuleAddressProbe() noexcept {
    try {
        captureEarlyModuleAddressProbe(winshipping_ps4_early_module_address_probe, {nullptr, prepareImportAddress, extendedInfo, standardInfo});
    } catch (...) {
        winshipping_ps4_early_module_address_probe.phase.store(3u, std::memory_order_release);
    }
}

}
