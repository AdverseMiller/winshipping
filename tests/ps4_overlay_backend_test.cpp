#include "platform/ps4/display/Ps4OverlayBackend.hpp"
#include "platform/ps4/transport/RasterWire.h"
#include "ui/UiDrawList.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace {

struct Sink {
    std::vector<std::uint8_t> bytes;
    unsigned presents{};
    bool fail{};
};

bool presentFrame(void* context, const std::uint8_t* bytes, std::size_t count) {
    auto& sink = *static_cast<Sink*>(context);
    if (sink.fail) return false;
    sink.bytes.assign(bytes, bytes + count);
    ++sink.presents;
    return true;
}

}

int main() {
    Winshipping::Ps4::Ps4OverlayBackend display;
    assert(!display.running() && !display.viewport());
    Sink sink;
    assert(!display.start({0, 32}, presentFrame, &sink));
    assert(display.start({64, 32}, presentFrame, &sink));
    assert(display.running() && display.viewport()->width == 64);
    const Unreal::PlayerBox player{1, 10, 5, 12, 16, true, true};
    Vancar::Ui::UiDrawList ui;
    ui.addFilledRectangle(2, 2, 2, 2, rgbToA2R10G10B10({0, 255, 0}));
    assert(display.submit({player}, &ui, {0, 255, 255}, {255, 0, 0}, {255, 128, 0}, nullptr));
    WinshippingPs4RasterHeader header{};
    assert(winshipping_ps4_validate_raster_frame(sink.bytes.data(), sink.bytes.size(), 0, &header) == WINSHIPPING_PS4_RASTER_NONE && header.sequence == 1);
    assert(header.contentX <= 2 && header.contentY <= 2 && header.contentWidth >= 20 && header.contentHeight >= 19);
    const std::size_t pixel = sizeof(header) + (static_cast<std::size_t>(5 - header.contentY) * header.contentWidth + 10 - header.contentX) * 4;
    assert(sink.bytes[pixel] >= 250 && sink.bytes[pixel + 1] >= 120 && sink.bytes[pixel + 2] <= 2 && sink.bytes[pixel + 3] == 255);
    sink.bytes.clear();
    sink.fail = true;
    assert(!display.submit({player}, nullptr, {0, 255, 255}, {255, 0, 0}, {255, 128, 0}, nullptr));
    assert(!display.running() && !display.viewport());
    display.stop();
    assert(!display.running());
    sink.fail = false;
    assert(display.start({64, 32}, presentFrame, &sink));
    assert(display.submit({player}, nullptr, {0, 255, 255}, {255, 0, 0}, {255, 128, 0}, nullptr));
    auto invalidBitmap = std::make_shared<Vancar::Ui::UiBitmap>();
    invalidBitmap->width = 257;
    invalidBitmap->height = 1;
    invalidBitmap->pixels.assign(257, 0xFFFFFFFF);
    Vancar::Ui::UiDrawList invalidUi;
    invalidUi.addBitmap(0, 0, invalidBitmap);
    assert(!display.submit({}, &invalidUi, {0, 255, 255}, {255, 0, 0}, {255, 128, 0}, nullptr));
    assert(!display.running() && display.clearFrame());
    assert(winshipping_ps4_validate_raster_frame(sink.bytes.data(), sink.bytes.size(), 1, &header) == WINSHIPPING_PS4_RASTER_NONE && header.sequence == 2 && header.pixelBytes == 0);

    Winshipping::Ps4::Ps4OverlayBackend menuDisplay;
    Sink menuSink;
    assert(menuDisplay.start({64, 32}, presentFrame, &menuSink));
    Vancar::Ui::UiDrawList menu;
    menu.addFilledRectangle(3, 4, 5, 6, rgbToA2R10G10B10({255, 180, 0}));
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, &menu) && menuSink.presents == 1);
    const auto firstMenu = menuSink.bytes;
    assert(winshipping_ps4_validate_raster_frame(firstMenu.data(), firstMenu.size(), 0, &header) == WINSHIPPING_PS4_RASTER_NONE && header.sequence == 1 && header.contentX == 3 && header.contentY == 4 && header.contentWidth == 5 && header.contentHeight == 6);
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, &menu) && menuSink.presents == 1 && menuSink.bytes == firstMenu);
    menu.addFilledRectangle(20, 10, 4, 3, rgbToA2R10G10B10({0, 180, 255}));
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, &menu) && menuSink.presents == 2);
    const auto changedMenu = menuSink.bytes;
    assert(winshipping_ps4_validate_raster_frame(changedMenu.data(), changedMenu.size(), 1, &header) == WINSHIPPING_PS4_RASTER_NONE && header.sequence == 2 && header.contentWidth == 21);
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, &menu) && menuSink.presents == 2 && menuSink.bytes == changedMenu);
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, nullptr) && menuSink.presents == 3);
    assert(winshipping_ps4_validate_raster_frame(menuSink.bytes.data(), menuSink.bytes.size(), 2, &header) == WINSHIPPING_PS4_RASTER_NONE && header.sequence == 3 && header.pixelBytes == 0);
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, nullptr) && menuSink.presents == 3);
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, &menu) && menuSink.presents == 4);
    assert(winshipping_ps4_validate_raster_frame(menuSink.bytes.data(), menuSink.bytes.size(), 3, &header) == WINSHIPPING_PS4_RASTER_NONE && header.sequence == 4 && header.contentWidth == 21);
    assert(std::memcmp(menuSink.bytes.data() + sizeof(header), changedMenu.data() + sizeof(header), changedMenu.size() - sizeof(header)) == 0);
    menuDisplay.stop();
    assert(menuDisplay.start({64, 32}, presentFrame, &menuSink));
    assert(menuDisplay.submit({}, nullptr, {}, {}, {}, &menu) && menuSink.presents == 5);
}
