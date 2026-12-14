#include "platform/ps4/game/EarlyColorProbe.hpp"

#include "platform/ps4/transport/RasterWire.h"

#include <cstddef>
#include <cstring>

namespace Winshipping::Ps4::Game {

bool buildEarlyColorProbe(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport) {
    if (!sequence || viewport.width != 1920u || viewport.height != 1080u) return false;
    constexpr std::uint16_t side = 128u;
    WinshippingPs4RasterHeader header{};
    header.sequence = sequence;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = static_cast<std::uint16_t>(viewport.width);
    header.viewportHeight = static_cast<std::uint16_t>(viewport.height);
    header.contentX = 64u;
    header.contentY = 64u;
    header.contentWidth = side;
    header.contentHeight = side;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = side * 4u;
    header.pixelBytes = header.strideBytes * side;
    header.totalBytes = sizeof(header) + header.pixelBytes;
    constexpr std::uint8_t palette[4][4] = {{255u, 0u, 0u, 255u}, {0u, 0u, 255u, 192u}, {0u, 255u, 0u, 128u}, {255u, 255u, 255u, 64u}};
    try {
        std::vector<std::uint8_t> candidate(header.totalBytes);
        std::memcpy(candidate.data(), &header, sizeof(header));
        for (std::uint32_t y = 0; y < side; ++y) {
            for (std::uint32_t x = 0; x < side; ++x) {
                const std::size_t offset = sizeof(header) + (y * side + x) * 4u;
                const std::uint32_t quadrant = (y >= 64u ? 2u : 0u) + (x >= 64u ? 1u : 0u);
                std::memcpy(candidate.data() + offset, palette[quadrant], 4u);
            }
        }
        if (winshipping_ps4_validate_raster_frame(candidate.data(), candidate.size(), 0u, nullptr) != WINSHIPPING_PS4_RASTER_NONE) return false;
        output.swap(candidate);
        return true;
    } catch (...) { return false; }
}

}
