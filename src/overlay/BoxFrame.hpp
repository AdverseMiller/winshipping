#pragma once

#include "Unreal.hpp"
#include "overlay/Color.hpp"

#include <cstdint>

namespace Winshipping::Overlay {

struct BoxPalette {
    RgbColor visible;
    RgbColor occluded;
    RgbColor downed;
};

struct ColoredBox {
    std::uint16_t x;
    std::uint16_t y;
    std::uint16_t width;
    std::uint16_t height;
    std::uint32_t color;
};

ColoredBox stylePlayerBox(const Unreal::PlayerBox& box, BoxPalette palette);

}
