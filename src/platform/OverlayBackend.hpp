#pragma once

#include "Unreal.hpp"
#include "overlay/Color.hpp"
#include "overlay/OverlayPrimitives.hpp"

#include <optional>
#include <vector>

namespace Vancar::Ui { class UiDrawList; }

namespace Winshipping::Platform {

class OverlayBackend {
  public:
    virtual ~OverlayBackend() = default;
    virtual bool submit(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* ui, RgbColor visibleColor, RgbColor occludedColor, RgbColor downedColor, const Vancar::Ui::UiDrawList* menuUi) = 0;
    virtual std::optional<OverlayViewport> viewport() = 0;
    virtual bool running() const = 0;
    virtual void stop() = 0;
};

}
