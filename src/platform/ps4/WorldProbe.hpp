#pragma once

#include "memory/ProcessMemory.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace Winshipping::Ps4 {

struct WorldProbe {
    std::uint64_t engine{};
    std::uint64_t viewport{};
    std::uint64_t world{};
    std::uint64_t gameState{};
    std::int32_t playerStates{};
};

std::optional<WorldProbe> probeWorld(ProcessMemory& memory, std::uint64_t imageBase, std::string& error);

}
