#pragma once

#include <cstdint>

struct RgbColor {
    std::uint8_t red{};
    std::uint8_t green{};
    std::uint8_t blue{};
};

constexpr bool operator==(RgbColor left, RgbColor right) {
    return left.red == right.red && left.green == right.green && left.blue == right.blue;
}

constexpr bool operator!=(RgbColor left, RgbColor right) {
    return !(left == right);
}

std::uint32_t rgbToA2R10G10B10(RgbColor color, std::uint8_t alpha = 255);
