#include "ui/UiDrawList.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <memory>
#include <vector>

namespace {

constexpr unsigned Width = 128u;
constexpr unsigned Height = 96u;

void pixel(void *context, int x, int y, std::uint32_t color) {
    auto& pixels = *static_cast<std::vector<std::uint32_t>*>(context);
    pixels[static_cast<std::size_t>(y) * Width + static_cast<std::size_t>(x)] = color;
}

void span(void *context, int x, int y, unsigned length, std::uint32_t color) {
    auto& pixels = *static_cast<std::vector<std::uint32_t>*>(context);
    std::fill_n(pixels.begin() + static_cast<std::size_t>(y) * Width + static_cast<std::size_t>(x), length, color);
}

std::uint32_t next(std::uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

void compare(const Vancar::Ui::UiDrawList& draw) {
    std::vector<std::uint32_t> baseline(static_cast<std::size_t>(Width) * Height);
    std::vector<std::uint32_t> spans(baseline.size());
    Vancar::Ui::rasterizeUi(draw, Width, Height, &baseline, pixel);
    Vancar::Ui::rasterizeUiWithSpans(draw, Width, Height, &spans, pixel, span);
    assert(baseline == spans);
}

}

int main() {
    Vancar::Ui::UiDrawList draw;
    draw.addFilledRectangle(-10, -10, 150, 120, 0xc83f40f0u);
    draw.addRoundedRectangle(-12, 4, 110, 76, 24, 0xd6a095a0u);
    draw.addRectangle(34, 18, 80, 50, 3, 0xe07ff140u);
    draw.addLine(-20, 90, 150, -20, 7, 0xff02a028u);
    draw.addText(4, 7, 90, 20, "Raster parity", 0xf11a8220u, 0xc1122440u, 0xca15154au);
    draw.addCircle(64, 50, 32, 4, 0xf13558a0u);
    auto bitmap = std::make_shared<Vancar::Ui::UiBitmap>();
    bitmap->width = 4;
    bitmap->height = 4;
    bitmap->pixels = {0, 0xf1234567u, 0xc8aabbccu, 0, 0xffffffffu, 0, 0, 0xfabcdef0u, 0, 0xf456789au, 0, 0, 0, 0, 0, 0xf0123456u, 0};
    draw.addBitmap(90, 76, bitmap);
    draw.addLlamaMarker(20, 60);
    compare(draw);

    std::uint32_t random = 0x6d2b79f5u;
    for (int frame = 0; frame < 200; ++frame) {
        draw.clear();
        if ((frame % 5) == 0) draw.addScissor(static_cast<int>(next(random) % 120u) - 40, static_cast<int>(next(random) % 100u) - 30, static_cast<int>(next(random) % 120u), static_cast<int>(next(random) % 90u));
        for (int command = 0; command < 20; ++command) {
            const int x = static_cast<int>(next(random) % 200u) - 40;
            const int y = static_cast<int>(next(random) % 160u) - 30;
            const int width = static_cast<int>(next(random) % 110u);
            const int height = static_cast<int>(next(random) % 90u);
            const std::uint32_t color = next(random);
            switch (next(random) % 4u) {
            case 0: draw.addFilledRectangle(x, y, width, height, color); break;
            case 1: draw.addRoundedRectangle(x, y, width, height, next(random) % 40u, color); break;
            case 2: draw.addRectangle(x, y, width, height, next(random) % 8u + 1u, color); break;
            case 3: draw.addLine(x, y, x + width, y + height, next(random) % 5u + 1u, color); break;
            }
        }
        compare(draw);
    }
}
