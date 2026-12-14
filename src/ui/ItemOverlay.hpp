#pragma once

#include "Unreal.hpp"
#include "ui/ItemIconCatalog.hpp"

#include <vector>

namespace Winshipping::Ui {

void drawItemMarkers(Vancar::Ui::UiDrawList& draw, ItemIconCatalog& icons, const std::vector<Unreal::ItemMarker>& markers, int screenWidth = 1920, int screenHeight = 1080, bool keywordTracers = false);

}
