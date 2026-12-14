#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Ps4 {

struct RelativePosition {
    double x{};
    double y{};
    double z{};
};

struct PlayerProbeEntry {
    std::uint64_t playerState{};
    std::uint64_t pawn{};
    std::uint64_t root{};
    std::uint64_t mesh{};
    std::uint8_t team{};
    std::uint8_t dbnoFlags{};
    std::optional<RelativePosition> relativePosition;
    std::optional<bool> isBot{};
};

struct PlayerProbeResult {
    std::size_t rawCount{};
    std::size_t finalCount{};
    std::size_t resolvedPawns{};
    std::size_t invalidStates{};
    std::size_t unreadableStates{};
    std::size_t invalidPawns{};
    std::size_t unreadablePawns{};
    std::size_t unreadableRoots{};
    bool arrayDrifted{};
    std::vector<PlayerProbeEntry> players;
};

std::optional<PlayerProbeResult> probePlayers(ProcessMemory& memory, const WorldProbe& world, std::string& error, bool readBotFlags = false);

}
