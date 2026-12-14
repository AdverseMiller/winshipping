#pragma once

#include "platform/ps4/display/ingame/KernelModuleInfoExAbi.hpp"
#include "platform/ps4/game/EarlyModuleInventory.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>

namespace Winshipping::Ps4::Game {

enum class EarlyModuleAddressKind : std::uint32_t { VideoOutRegister, GnmSubmitAndFlip, CallbackVideoOutRegister };
enum class EarlyModuleAddressPreflight : std::int32_t { Ready = 0, IdentityRejected = -1, InvalidAddress = -2, ThunkRegionRejected = -3, SlotRegionRejected = -4, ThunkReadRejected = -5, ThunkMismatch = -6, SlotReadRejected = -7, TargetRegionRejected = -8, FinalIdentityChanged = -9 };

inline constexpr std::int32_t EarlyModuleAddressNotCalled = std::numeric_limits<std::int32_t>::min();

struct EarlyModuleAddressEntry {
    EarlyModuleAddressKind kind{};
    std::int32_t preflightResult{EarlyModuleAddressNotCalled};
    std::int32_t pid{};
    std::uint64_t imageBase{};
    std::uint64_t thunk{};
    std::uint64_t slot{};
    std::uint64_t target{};
    std::uint64_t targetRegionBegin{};
    std::uint64_t targetRegionEnd{};
    std::int32_t targetRegionProtection{};
    std::int32_t extendedResult{EarlyModuleAddressNotCalled};
    Ingame::KernelModuleInfoExAbi extended{};
    std::int32_t standardResult{EarlyModuleAddressNotCalled};
    EarlyModuleEntry standard{};
};

struct EarlyModuleAddressProbe {
    std::atomic<std::uint32_t> phase{0u};
    std::array<EarlyModuleAddressEntry, 3> entries{};
};

struct EarlyModuleAddressProbeOps {
    void* context{};
    std::int32_t (*prepare)(void*, EarlyModuleAddressKind, EarlyModuleAddressEntry&){};
    std::int32_t (*extended)(void*, std::uint64_t, std::uint32_t, Ingame::KernelModuleInfoExAbi&){};
    std::int32_t (*standard)(void*, std::int32_t, EarlyModuleEntry&){};
};

bool captureEarlyModuleAddressProbe(EarlyModuleAddressProbe& output, EarlyModuleAddressProbeOps ops);
void captureNativeEarlyModuleAddressProbe() noexcept;

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Game::EarlyModuleAddressProbe winshipping_ps4_early_module_address_probe;
