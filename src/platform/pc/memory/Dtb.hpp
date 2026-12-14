#pragma once

#include "platform/pc/memory/NativeMemory.hpp"

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace Dtb {
using PhysicalRanges = std::vector<std::pair<std::uint64_t, std::uint64_t>>;

struct KernelStartBlock {
    std::uint64_t dtb{};
    std::uint64_t hint{};
};

std::uint64_t mask(std::uint64_t cr3);
std::optional<KernelStartBlock> findKernelStartBlock(GuestPhysicalMemory &memory);
std::optional<PhysicalRanges> physicalRanges(const GuestPhysicalMemoryMetadata &metadata);
bool mapsPeImage(GuestPhysicalMemory &memory, std::uint64_t dtb, std::uint64_t imageBase,
                 const PhysicalRanges &ranges);
std::vector<std::uint64_t> recoverPeCandidates(GuestPhysicalMemory &memory, std::uint64_t imageBase,
                                               const PhysicalRanges &ranges);
std::optional<std::uint64_t> findNtoskrnl(GuestPhysicalMemory &memory, std::uint64_t dtb,
                                          std::uint64_t virtualHint, const PhysicalRanges &ranges);
}
