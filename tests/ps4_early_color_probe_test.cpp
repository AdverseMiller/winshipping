#include "platform/ps4/game/EarlyColorProbe.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace Winshipping::Ps4::Game;

int main() {
    std::vector<std::uint8_t> frame{0xa5u};
    assert(!buildEarlyColorProbe(frame, 0u, {1920u, 1080u}) && frame == std::vector<std::uint8_t>{0xa5u});
    assert(!buildEarlyColorProbe(frame, 1u, {1280u, 720u}) && frame == std::vector<std::uint8_t>{0xa5u});
    assert(buildEarlyColorProbe(frame, 1u, {1920u, 1080u}));
    WinshippingPs4RasterHeader header{};
    assert(winshipping_ps4_validate_raster_frame(frame.data(), frame.size(), 0u, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.sequence == 1u && header.viewportWidth == 1920u && header.viewportHeight == 1080u);
    assert(header.contentX == 64u && header.contentY == 64u && header.contentWidth == 128u && header.contentHeight == 128u && header.strideBytes == 512u && header.pixelBytes == 65536u);
    constexpr std::array<std::array<std::uint8_t, 4>, 4> palette{{{{255u, 0u, 0u, 255u}}, {{0u, 0u, 255u, 192u}}, {{0u, 255u, 0u, 128u}}, {{255u, 255u, 255u, 64u}}}};
    for (std::uint32_t y = 0; y < 128u; ++y) {
        for (std::uint32_t x = 0; x < 128u; ++x) {
            const std::size_t offset = sizeof(header) + (y * 128u + x) * 4u;
            const std::size_t quadrant = (y >= 64u ? 2u : 0u) + (x >= 64u ? 1u : 0u);
            for (std::size_t channel = 0; channel < 4u; ++channel) assert(frame[offset + channel] == palette[quadrant][channel]);
        }
    }
}
