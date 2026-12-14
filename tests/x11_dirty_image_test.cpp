#include "platform/linux/X11DirtyImage.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

void drawBox(std::vector<std::uint32_t>& pixels, unsigned width, unsigned x, unsigned y) {
    for (unsigned row = 0; row < 80; ++row) {
        for (unsigned column = 0; column < 60; ++column) {
            if (row < 2 || row >= 78 || column < 2 || column >= 58) pixels[static_cast<std::size_t>(y + row) * width + x + column] = 0xffffffffU;
        }
    }
}

std::size_t apply(const std::vector<std::uint32_t>& current, std::vector<std::uint32_t>& previous, std::vector<std::uint32_t>& remote, unsigned width, unsigned height, bool& previousValid) {
    const auto rectangles = Winshipping::Linux::dirtyImageRectangles(current.data(), previous.data(), width, height, previousValid);
    std::size_t pixels = 0;
    for (const auto& rectangle : rectangles) pixels += static_cast<std::size_t>(rectangle.width) * rectangle.height;
    Winshipping::Linux::copyDirtyImageRectangles(remote.data(), current.data(), width, rectangles);
    Winshipping::Linux::copyDirtyImageRectangles(previous.data(), current.data(), width, rectangles);
    previousValid = true;
    assert(previous == current);
    assert(remote == current);
    return pixels;
}

}

int main() {
    constexpr unsigned width = 1920;
    constexpr unsigned height = 1080;
    const std::size_t fullPixels = static_cast<std::size_t>(width) * height;
    std::vector<std::uint32_t> current(fullPixels);
    std::vector<std::uint32_t> previous(fullPixels);
    std::vector<std::uint32_t> remote(fullPixels);
    bool previousValid = false;
    assert(apply(current, previous, remote, width, height, previousValid) == fullPixels);
    assert(apply(current, previous, remote, width, height, previousValid) == 0);
    std::size_t uploadedPixels = 0;
    for (unsigned frame = 0; frame < 100; ++frame) {
        std::fill(current.begin(), current.end(), 0);
        for (unsigned row = 0; row < 4; ++row) {
            for (unsigned column = 0; column < 5; ++column) drawBox(current, width, 100 + column * 340 + frame % 16, 100 + row * 210 + frame % 8);
        }
        uploadedPixels += apply(current, previous, remote, width, height, previousValid);
    }
    assert(uploadedPixels < fullPixels * 40);
    std::fill(current.begin(), current.end(), 0);
    apply(current, previous, remote, width, height, previousValid);
    std::fill(current.begin(), current.end(), 0xffffffffU);
    assert(apply(current, previous, remote, width, height, previousValid) == fullPixels);
    std::printf("sparse upload: %.1f%% of full frames\n", 100.0 * uploadedPixels / (fullPixels * 100));

    constexpr unsigned oddWidth = 129;
    constexpr unsigned oddHeight = 65;
    std::vector<std::uint32_t> oddCurrent(static_cast<std::size_t>(oddWidth) * oddHeight);
    std::vector<std::uint32_t> oddPrevious(oddCurrent.size());
    std::vector<std::uint32_t> oddRemote(oddCurrent.size());
    previousValid = false;
    apply(oddCurrent, oddPrevious, oddRemote, oddWidth, oddHeight, previousValid);
    oddCurrent.front() = 0xff000000U;
    oddCurrent.back() = 0xff00ff00U;
    apply(oddCurrent, oddPrevious, oddRemote, oddWidth, oddHeight, previousValid);
    oddCurrent.front() = 0;
    oddCurrent.back() = 0;
    apply(oddCurrent, oddPrevious, oddRemote, oddWidth, oddHeight, previousValid);
    assert(Winshipping::Linux::dirtyImageRectangles(oddCurrent.data(), oddPrevious.data(), 0, oddHeight, true).empty());
}
