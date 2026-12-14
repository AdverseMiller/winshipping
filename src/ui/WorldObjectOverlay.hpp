#pragma once

#include "Unreal.hpp"
#include "ui/UiDrawList.hpp"

#include <vector>

namespace Winshipping::Ui {

void drawWorldObjectMarkers(Vancar::Ui::UiDrawList& draw, const std::vector<Unreal::WorldObjectMarker>& markers, int screenWidth, int screenHeight);

}
