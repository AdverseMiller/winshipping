#pragma once

#include <chrono>

namespace Winshipping::Ps4::Game {

inline std::chrono::steady_clock::time_point nextRuntimeFrameDeadline(std::chrono::steady_clock::time_point previous, std::chrono::steady_clock::time_point completed, std::chrono::microseconds period) {
    if (period <= std::chrono::microseconds::zero()) return completed + std::chrono::microseconds(1);
    const auto next = previous + period;
    if (next > completed) return next;
    return next + period * ((completed - next) / period + 1);
}

}
