#include "overlay/BoxFrame.hpp"
#include "platform/ps4/game/SceneComposer.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

std::array<std::uint8_t, 4> pixel(const std::vector<std::uint8_t>& frame, const WinshippingPs4RasterHeader& header, unsigned x, unsigned y) {
    if (x < header.contentX || y < header.contentY || x >= header.contentX + header.contentWidth || y >= header.contentY + header.contentHeight) return {};
    const std::size_t offset = sizeof(header) + (static_cast<std::size_t>(y - header.contentY) * header.contentWidth + x - header.contentX) * 4;
    return {frame[offset], frame[offset + 1], frame[offset + 2], frame[offset + 3]};
}

}

int main() {
    const OverlayViewport viewport{80, 60};
    const Winshipping::Overlay::BoxPalette palette{{0, 255, 0}, {255, 0, 0}, {255, 165, 0}};
    const std::vector<Unreal::PlayerBox> players{{1, 10, 10, 12, 20, true, false}, {2, 30, 10, 12, 20, true, true}};
    Vancar::Ui::UiDrawList itemUi;
    itemUi.addFilledRectangle(50, 30, 4, 4, rgbToA2R10G10B10({0, 0, 255}));
    Vancar::Ui::UiDrawList menuUi;
    menuUi.addFilledRectangle(10, 10, 2, 2, rgbToA2R10G10B10({255, 255, 255}));
    std::vector<std::uint8_t> frame;
    assert(Winshipping::Ps4::Game::composeSceneFrame(frame, 3, viewport, players, palette, &itemUi, &menuUi));
    WinshippingPs4RasterHeader header{};
    assert(winshipping_ps4_validate_raster_frame(frame.data(), frame.size(), 2, &header) == WINSHIPPING_PS4_RASTER_NONE);
    assert(pixel(frame, header, 10, 10) == (std::array<std::uint8_t, 4>{255, 255, 255, 255}));
    assert(pixel(frame, header, 12, 10) == (std::array<std::uint8_t, 4>{0, 255, 0, 255}));
    assert(pixel(frame, header, 30, 10) == (std::array<std::uint8_t, 4>{255, 165, 0, 255}));
    assert(pixel(frame, header, 51, 31) == (std::array<std::uint8_t, 4>{0, 0, 255, 255}));
    const auto prior = frame;
    const std::vector<Unreal::PlayerBox> invalid{{3, 79, 10, 2, 10, true, false}};
    assert(!Winshipping::Ps4::Game::composeSceneFrame(frame, 4, viewport, invalid, palette, nullptr, nullptr) && frame == prior);
    std::cout << "PS4 scene composer tests passed\n";
}
