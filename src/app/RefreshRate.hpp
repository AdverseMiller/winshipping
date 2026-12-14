#pragma once

#include <charconv>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

namespace Winshipping::App {

inline constexpr std::uint16_t MinimumOverlayRefreshRateHz = 1;
inline constexpr std::uint16_t MaximumOverlayRefreshRateHz = 1000;

inline std::optional<std::uint16_t> parseOverlayRefreshRateHz(std::string_view value) {
    unsigned parsed{};
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (value.empty() || result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed < MinimumOverlayRefreshRateHz || parsed > MaximumOverlayRefreshRateHz) return std::nullopt;
    return static_cast<std::uint16_t>(parsed);
}

inline constexpr std::chrono::microseconds overlayRefreshInterval(std::uint16_t hz) { return std::chrono::microseconds{(1000000 + hz / 2) / hz}; }

}
