#pragma once

#include "platform/pc/memory/Dtb.hpp"
#include "platform/pc/memory/NativeMemory.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace Winshipping {

struct AttachedGame {
    GuestProcess process;
    std::uint32_t pid{};
    std::uint64_t processAddress{};
    std::uint64_t imageBase{};
    std::uint64_t dtb{};
    bool nameFallback{};
};

std::optional<AttachedGame> findGame(WindowsKernel& os, GuestPhysicalMemory& physicalMemory, const Dtb::PhysicalRanges& ranges, std::string& reason);

}
