#include "platform/ps4/game/EarlyMenuFrame.hpp"

#include "platform/ps4/game/RuntimeSession.hpp"
#include "platform/ps4/input/PadMenuSession.hpp"
#include "platform/ps4/transport/RasterFrame.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <chrono>
#include <utility>

namespace Winshipping::Ps4::Game {

bool buildEarlyMenuFrame(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport) {
    if (!sequence || viewport.width != EarlyMenuViewport.width || viewport.height != EarlyMenuViewport.height) return false;
    try {
        MenuSettings effective;
        MenuSettings persistent = effective;
        Input::PadMenuSession menu;
        menu.setMaximumOverlayRefreshRateHz(MaximumPs4OverlayRefreshHz);
        menu.update(Input::PadButton::Options | Input::PadButton::TouchPad, viewport, std::chrono::steady_clock::now(), effective, persistent, {});
        if (!menu.visible() || menu.frame().empty()) return false;
        std::vector<Overlay::ColoredBox> boxes;
        std::vector<std::uint8_t> candidate;
        if (!Transport::buildRasterFrame(candidate, sequence, viewport, boxes, nullptr, &menu.frame())) return false;
        WinshippingPs4RasterHeader header{};
        if (winshipping_ps4_validate_raster_frame(candidate.data(), candidate.size(), 0, &header) != WINSHIPPING_PS4_RASTER_NONE || !header.pixelBytes || header.viewportWidth != viewport.width || header.viewportHeight != viewport.height) return false;
        output.swap(candidate);
        return true;
    } catch (...) { return false; }
}

}
