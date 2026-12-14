#include "platform/ps4/game/RuntimeFovCircle.hpp"

#include "aim/AimFov.hpp"
#include "overlay/Color.hpp"

namespace Winshipping::Ps4::Game {

void drawRuntimeFovCircle(Vancar::Ui::UiDrawList& draw, const MenuSettings& settings, double cameraFovDegrees, OverlayViewport viewport) {
    if (!settings.aimEnabled || !settings.aimFovCircle || !viewport) return;
    const auto radius = Aim::projectedFovCircleRadius(settings.aimFovDegrees, cameraFovDegrees, viewport.width, viewport.height);
    if (!radius) return;
    const std::uint32_t color = (rgbToA2R10G10B10({91, 214, 221}) & 0x3FFFFFFFU) | 0x80000000U;
    draw.addCircle(static_cast<int>(viewport.width / 2), static_cast<int>(viewport.height / 2), static_cast<unsigned>(*radius), 2, color);
}

}
