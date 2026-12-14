#include "overlay/BoxFrame.hpp"
#include "platform/ps4/transport/RasterFrame.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <vector>

namespace {

using Rgba = std::array<std::uint8_t, 4>;

Rgba pixelAt(const std::vector<std::uint8_t>& bytes, const WinshippingPs4RasterHeader& header, unsigned x, unsigned y) {
    if (x < header.contentX || y < header.contentY || x >= header.contentX + header.contentWidth || y >= header.contentY + header.contentHeight) return {};
    const std::size_t offset = sizeof(header) + (static_cast<std::size_t>(y - header.contentY) * header.contentWidth + x - header.contentX) * 4;
    return Rgba{bytes[offset], bytes[offset + 1], bytes[offset + 2], bytes[offset + 3]};
}

void emit(void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * 128 + x) = color; }

Rgba rgba(std::uint32_t color) {
    const auto channel = [](std::uint32_t value) { return static_cast<std::uint8_t>((value * 255U + 511U) / 1023U); };
    return Rgba{channel((color >> 20U) & 1023U), channel((color >> 10U) & 1023U), channel(color & 1023U), static_cast<std::uint8_t>(((color >> 30U) & 3U) * 85U)};
}

}

int main() {
    const OverlayViewport viewport{128, 80};
    const Winshipping::Overlay::BoxPalette palette{{245, 200, 40}, {210, 50, 50}, {240, 120, 30}};
    const Unreal::PlayerBox player{1, 30, 20, 10, 12, true, false};
    const std::vector<Winshipping::Overlay::ColoredBox> boxes{Winshipping::Overlay::stylePlayerBox(player, palette)};
    Vancar::Ui::UiDrawList overlay;
    overlay.addFilledRectangle(4, 4, 2, 2, rgbToA2R10G10B10({255, 0, 0}));
    overlay.addText(8, 4, 40, 24, "A", rgbToA2R10G10B10({255, 255, 255}));
    overlay.addRoundedRectangle(55, 30, 10, 10, 2, rgbToA2R10G10B10({240, 40, 180}));
    overlay.addLlamaMarker(100, 60);
    auto icon = std::make_shared<Vancar::Ui::UiBitmap>();
    icon->width = 2;
    icon->height = 2;
    icon->pixels.assign(4, rgbToA2R10G10B10({0, 0, 255}));
    overlay.addBitmap(70, 10, icon);
    Vancar::Ui::UiDrawList menu;
    menu.addFilledRectangle(4, 4, 2, 2, rgbToA2R10G10B10({0, 255, 0}));
    std::vector<std::uint8_t> bytes;
    assert(Winshipping::Ps4::Transport::buildRasterFrame(bytes, 11, viewport, boxes, &overlay, &menu));
    WinshippingPs4RasterHeader header{};
    assert(winshipping_ps4_validate_raster_frame(bytes.data(), bytes.size(), 10, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.sequence == 11 && header.viewportWidth == 128 && header.viewportHeight == 80 && header.pixelFormat == WINSHIPPING_PS4_RASTER_FORMAT_RGBA8);
    assert(header.contentWidth > 0 && header.contentHeight > 0 && bytes.size() == sizeof(header) + header.pixelBytes);
    assert(pixelAt(bytes, header, 4, 4) == Rgba({0, 255, 0, 255}));
    assert(pixelAt(bytes, header, 71, 11) == Rgba({0, 0, 255, 255}));
    assert(pixelAt(bytes, header, 30, 20) == rgba(boxes[0].color));
    assert(pixelAt(bytes, header, 0, 0) == Rgba{});
    bool sawText = false;
    for (unsigned y = 4; y < 28; ++y) for (unsigned x = 8; x < 48; ++x) sawText |= pixelAt(bytes, header, x, y)[3] != 0;
    assert(sawText);

    std::vector<std::uint32_t> expected(viewport.width * viewport.height);
    Vancar::Ui::UiDrawList boxUi;
    boxUi.addRectangle(boxes[0].x, boxes[0].y, boxes[0].width, boxes[0].height, 2, boxes[0].color);
    Vancar::Ui::rasterizeUi(boxUi, viewport.width, viewport.height, &expected, emit);
    Vancar::Ui::rasterizeUi(overlay, viewport.width, viewport.height, &expected, emit);
    Vancar::Ui::rasterizeUi(menu, viewport.width, viewport.height, &expected, emit);
    for (unsigned y = 0; y < viewport.height; ++y) for (unsigned x = 0; x < viewport.width; ++x) assert(pixelAt(bytes, header, x, y) == rgba(expected[static_cast<std::size_t>(y) * viewport.width + x]));

    const std::vector<std::uint8_t> prior = bytes;
    assert(!Winshipping::Ps4::Transport::buildRasterFrame(bytes, 0, viewport, boxes, &overlay, &menu) && bytes == prior);
    const std::vector<Winshipping::Overlay::ColoredBox> invalidBoxes{{127, 20, 2, 5, boxes[0].color}};
    assert(!Winshipping::Ps4::Transport::buildRasterFrame(bytes, 12, viewport, invalidBoxes, &overlay, &menu) && bytes == prior);
    auto invalidIcon = std::make_shared<Vancar::Ui::UiBitmap>();
    invalidIcon->width = 257;
    invalidIcon->height = 1;
    invalidIcon->pixels.assign(257, boxes[0].color);
    Vancar::Ui::UiDrawList invalidUi;
    invalidUi.addBitmap(0, 0, invalidIcon);
    assert(!Winshipping::Ps4::Transport::buildRasterFrame(bytes, 12, viewport, {}, &invalidUi, nullptr) && bytes == prior);
    assert(Winshipping::Ps4::Transport::buildRasterFrame(bytes, 12, viewport, {}, nullptr, nullptr));
    assert(bytes.size() == sizeof(WinshippingPs4RasterHeader));
    assert(winshipping_ps4_validate_raster_frame(bytes.data(), bytes.size(), 11, &header) == WINSHIPPING_PS4_RASTER_NONE && header.contentWidth == 0 && header.pixelBytes == 0);
    Vancar::Ui::UiDrawList filled;
    Vancar::Ui::UiDrawList cleared;
    filled.addFilledRectangle(11, 15, 3, 2, rgbToA2R10G10B10({255, 0, 0}));
    cleared.addFilledRectangle(11, 15, 3, 2, 0);
    assert(Winshipping::Ps4::Transport::buildRasterFrame(bytes, 13, viewport, {}, &filled, &cleared));
    assert(winshipping_ps4_validate_raster_frame(bytes.data(), bytes.size(), 12, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.contentX == 11 && header.contentY == 15 && header.contentWidth == 3 && header.contentHeight == 2);
    assert(pixelAt(bytes, header, 11, 15) == Rgba({255, 0, 0, 255}));
    Vancar::Ui::UiDrawList repeatedColors;
    const std::uint32_t amber = rgbToA2R10G10B10({255, 180, 40});
    const std::uint32_t blue = rgbToA2R10G10B10({20, 80, 240});
    repeatedColors.addFilledRectangle(10, 10, 40, 20, amber);
    repeatedColors.addFilledRectangle(20, 14, 20, 8, blue);
    repeatedColors.addFilledRectangle(0, 0, 2, 2, amber);
    assert(Winshipping::Ps4::Transport::buildRasterFrame(bytes, 14, viewport, {}, &repeatedColors, nullptr));
    assert(winshipping_ps4_validate_raster_frame(bytes.data(), bytes.size(), 13, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.contentX == 0 && header.contentY == 0 && header.contentWidth == 50 && header.contentHeight == 30);
    assert(pixelAt(bytes, header, 0, 0) == rgba(amber));
    assert(pixelAt(bytes, header, 10, 10) == rgba(amber));
    assert(pixelAt(bytes, header, 20, 14) == rgba(blue));
    assert(pixelAt(bytes, header, 19, 14) == rgba(amber));
    assert(pixelAt(bytes, header, 50, 30) == Rgba{});
    Winshipping::Ps4::Transport::RasterFrameWorkspace workspace;
    std::vector<std::uint8_t> reused;
    Vancar::Ui::UiDrawList first;
    first.addFilledRectangle(1, 1, 2, 2, amber);
    assert(workspace.build(reused, 1, viewport, {}, &first, nullptr));
    assert(winshipping_ps4_validate_raster_frame(reused.data(), reused.size(), 0, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(pixelAt(reused, header, 1, 1) == rgba(amber));
    Vancar::Ui::UiDrawList second;
    second.addFilledRectangle(90, 60, 2, 2, blue);
    assert(workspace.build(reused, 2, viewport, {}, &second, nullptr));
    assert(winshipping_ps4_validate_raster_frame(reused.data(), reused.size(), 1, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.contentX == 90 && header.contentY == 60 && pixelAt(reused, header, 1, 1) == Rgba{} && pixelAt(reused, header, 90, 60) == rgba(blue));
    const std::vector<std::uint8_t> lastValid = reused;
    assert(!workspace.build(reused, 0, viewport, {}, &first, nullptr) && reused == lastValid);
    assert(workspace.build(reused, 3, viewport, {}, nullptr, nullptr));
    assert(workspace.build(reused, 4, viewport, {}, &first, nullptr));
    assert(winshipping_ps4_validate_raster_frame(reused.data(), reused.size(), 3, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.contentX == 1 && header.contentY == 1 && pixelAt(reused, header, 90, 60) == Rgba{});
    assert(workspace.build(reused, 5, {64, 40}, {}, &first, nullptr));
    assert(winshipping_ps4_validate_raster_frame(reused.data(), reused.size(), 4, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(header.viewportWidth == 64 && header.viewportHeight == 40 && pixelAt(reused, header, 1, 1) == rgba(amber));
    std::cout << "PS4 raster frame tests passed\n";
}
