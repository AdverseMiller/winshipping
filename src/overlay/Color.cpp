#include "overlay/Color.hpp"

std::uint32_t rgbToA2R10G10B10(RgbColor color, std::uint8_t alpha) {
    const auto expand = [](std::uint8_t channel) -> std::uint32_t { return (static_cast<std::uint32_t>(channel) * 1023U + 127U) / 255U; };
    const std::uint32_t a = (static_cast<std::uint32_t>(alpha) * 3U + 127U) / 255U;
    return (a << 30U) | (expand(color.red) << 20U) | (expand(color.green) << 10U) | expand(color.blue);
}
