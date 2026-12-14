#include "platform/linux/X11DirtyImage.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace Winshipping::Linux {
namespace {

constexpr unsigned TileWidth = 128;
constexpr unsigned TileHeight = 64;

}

std::vector<DirtyImageRectangle> dirtyImageRectangles(const std::uint32_t* current, const std::uint32_t* previous, unsigned width, unsigned height, bool previousValid) {
    if (!width || !height) return {};
    if (!previousValid) return {{0, 0, width, height}};
    const unsigned columns = (width + TileWidth - 1) / TileWidth;
    const unsigned rows = (height + TileHeight - 1) / TileHeight;
    const std::size_t totalPixels = static_cast<std::size_t>(width) * height;
    std::vector<unsigned char> changed(static_cast<std::size_t>(columns) * rows);
    std::size_t changedPixels = 0;
    for (unsigned tileY = 0; tileY < rows; ++tileY) {
        const unsigned y = tileY * TileHeight;
        const unsigned tileHeight = std::min(TileHeight, height - y);
        for (unsigned tileX = 0; tileX < columns; ++tileX) {
            const unsigned x = tileX * TileWidth;
            const unsigned tileWidth = std::min(TileWidth, width - x);
            const std::size_t rowBytes = static_cast<std::size_t>(tileWidth) * sizeof(std::uint32_t);
            for (unsigned row = 0; row < tileHeight; ++row) {
                const std::size_t offset = static_cast<std::size_t>(y + row) * width + x;
                if (std::memcmp(current + offset, previous + offset, rowBytes) == 0) continue;
                changed[static_cast<std::size_t>(tileY) * columns + tileX] = 1;
                changedPixels += static_cast<std::size_t>(tileWidth) * tileHeight;
                if (changedPixels > totalPixels / 2) return {{0, 0, width, height}};
                break;
            }
        }
    }
    std::vector<DirtyImageRectangle> rectangles;
    for (unsigned tileY = 0; tileY < rows; ++tileY) {
        unsigned tileX = 0;
        while (tileX < columns) {
            if (!changed[static_cast<std::size_t>(tileY) * columns + tileX]) { ++tileX; continue; }
            const unsigned start = tileX;
            while (tileX < columns && changed[static_cast<std::size_t>(tileY) * columns + tileX]) ++tileX;
            const unsigned x = start * TileWidth;
            const unsigned y = tileY * TileHeight;
            rectangles.push_back({x, y, std::min(width, tileX * TileWidth) - x, std::min(TileHeight, height - y)});
            if (rectangles.size() > 256) return {{0, 0, width, height}};
        }
    }
    return rectangles;
}

void copyDirtyImageRectangles(std::uint32_t* destination, const std::uint32_t* source, unsigned width, const std::vector<DirtyImageRectangle>& rectangles) {
    for (const auto& rectangle : rectangles) {
        for (unsigned row = 0; row < rectangle.height; ++row) {
            const std::size_t offset = static_cast<std::size_t>(rectangle.y + row) * width + rectangle.x;
            std::memcpy(destination + offset, source + offset, static_cast<std::size_t>(rectangle.width) * sizeof(std::uint32_t));
        }
    }
}

}
