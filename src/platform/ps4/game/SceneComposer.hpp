#pragma once

#include "Unreal.hpp"
#include "overlay/BoxFrame.hpp"
#include "overlay/OverlayPrimitives.hpp"
#include "ui/UiDrawList.hpp"

#include <cstdint>
#include <vector>

namespace Winshipping::Ps4::Game {

bool composeSceneFrame(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport, const std::vector<Unreal::PlayerBox>& players, Overlay::BoxPalette palette, const Vancar::Ui::UiDrawList* itemUi, const Vancar::Ui::UiDrawList* menuUi);

}
