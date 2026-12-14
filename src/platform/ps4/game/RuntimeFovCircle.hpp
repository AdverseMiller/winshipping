#pragma once

#include "app/MenuSettings.hpp"
#include "platform/OverlayBackend.hpp"
#include "ui/UiDrawList.hpp"

namespace Winshipping::Ps4::Game {

void drawRuntimeFovCircle(Vancar::Ui::UiDrawList& draw, const MenuSettings& settings, double cameraFovDegrees, OverlayViewport viewport);

}
