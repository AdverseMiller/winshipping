#pragma once

#include <cstdint>
#include <vector>

namespace Winshipping::Linux {

struct DirtyImageRectangle {
    unsigned x{};
    unsigned y{};
    unsigned width{};
    unsigned height{};
};

std::vector<DirtyImageRectangle> dirtyImageRectangles(const std::uint32_t* current, const std::uint32_t* previous, unsigned width, unsigned height, bool previousValid);
void copyDirtyImageRectangles(std::uint32_t* destination, const std::uint32_t* source, unsigned width, const std::vector<DirtyImageRectangle>& rectangles);

}
