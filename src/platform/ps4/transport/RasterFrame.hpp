#pragma once

#include "overlay/BoxFrame.hpp"
#include "overlay/OverlayPrimitives.hpp"
#include "ui/UiDrawList.hpp"

#include <cstdint>
#include <vector>

namespace Winshipping::Ps4::Transport {

class RasterFrameWorkspace {
  public:
    bool build(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport, const std::vector<Overlay::ColoredBox>& boxes, const Vancar::Ui::UiDrawList* overlayUi, const Vancar::Ui::UiDrawList* menuUi);

  private:
    OverlayViewport surfaceViewport_{};
    std::vector<std::uint32_t> pixels_;
    std::vector<std::uint8_t> candidate_;
    unsigned dirtyLeft_{};
    unsigned dirtyTop_{};
    unsigned dirtyRight_{};
    unsigned dirtyBottom_{};
    bool dirty_{};
};

bool buildRasterFrame(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport, const std::vector<Overlay::ColoredBox>& boxes, const Vancar::Ui::UiDrawList* overlayUi, const Vancar::Ui::UiDrawList* menuUi);

}
