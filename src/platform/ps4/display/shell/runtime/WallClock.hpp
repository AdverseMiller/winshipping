#pragma once

#include <chrono>
#include <cstdint>

namespace Winshipping::Ps4::Shell {

struct WallClockStats {
    std::uint64_t ticks{};
    std::uint64_t frequency{};
    std::uint64_t microseconds{};
    std::uint32_t usingTsc{};
};

bool wallMicrosecondsFromTicks(std::uint64_t ticks, std::uint64_t frequency, std::uint64_t& microseconds);
std::chrono::steady_clock::time_point wallClockNow();

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::WallClockStats g_shellWallClockStats;
