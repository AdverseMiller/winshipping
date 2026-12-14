#pragma once

#include <optional>
#include <utility>

namespace Winshipping::Items {

std::optional<std::pair<int, int>> itemTracerEdge(double cameraHorizontal, double cameraVertical, unsigned screenWidth, unsigned screenHeight);

}
