#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Game {

inline constexpr std::size_t EarlyModuleInventoryCapacity = 256u;

struct EarlyModuleSegment {
    std::uint64_t begin{};
    std::uint32_t size{};
    std::int32_t protection{};
};

struct EarlyModuleEntry {
    std::uint32_t handle{};
    std::int32_t infoResult{};
    std::array<char, 256> name{};
    std::uint32_t segmentCount{};
    std::array<std::uint8_t, 20> fingerprint{};
    std::array<EarlyModuleSegment, 4> segments{};
};

struct EarlyModuleInventory {
    std::atomic<std::uint32_t> phase{0u};
    std::int32_t listResult{};
    std::uint32_t reportedCount{};
    std::uint32_t capturedCount{};
    std::array<EarlyModuleEntry, EarlyModuleInventoryCapacity> entries{};
};

struct EarlyModuleInventoryOps {
    void* context{};
    std::int32_t (*list)(void*, std::uint32_t*, std::size_t, std::size_t&){};
    std::int32_t (*info)(void*, std::uint32_t, EarlyModuleEntry&){};
};

bool captureEarlyModuleInventory(EarlyModuleInventory& output, EarlyModuleInventoryOps ops) noexcept;
void captureNativeEarlyModuleInventory() noexcept;

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Game::EarlyModuleInventory winshipping_ps4_early_module_inventory;
