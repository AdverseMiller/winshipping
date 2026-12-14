#include "items/ItemTracerProjection.hpp"

#include "math/Finite.hpp"

#include <algorithm>
#include <cmath>

namespace Winshipping::Items {

std::optional<std::pair<int, int>> itemTracerEdge(double cameraHorizontal, double cameraVertical, unsigned screenWidth, unsigned screenHeight) {
    if (screenWidth < 50 || screenHeight < 54 || !Winshipping::Math::isFinite(cameraHorizontal) || !Winshipping::Math::isFinite(cameraVertical)) return std::nullopt;
    double directionX = cameraHorizontal;
    double directionY = -cameraVertical;
    if (std::abs(directionX) < 0.000001 && std::abs(directionY) < 0.000001) directionY = 1.0;
    const double centerX = static_cast<double>(screenWidth) * 0.5;
    const double centerY = static_cast<double>(screenHeight) * 0.5;
    const double halfWidth = centerX - 18.0;
    const double halfHeight = centerY - 18.0;
    double scale = std::abs(directionX) > 0.000001 ? halfWidth / std::abs(directionX) : halfHeight / std::abs(directionY);
    if (std::abs(directionY) > 0.000001) scale = std::min(scale, halfHeight / std::abs(directionY));
    return std::pair<int, int>{static_cast<int>(std::lround(centerX + directionX * scale)), static_cast<int>(std::lround(centerY + directionY * scale))};
}

}
