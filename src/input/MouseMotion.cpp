#include "input/MouseMotion.hpp"
#include "math/Finite.hpp"

#include <algorithm>
#include <cmath>

MouseCounts MouseMotion::step(double pitchDegrees, double yawDegrees, double degreesPerCount) {
    if (!Winshipping::Math::isFinite(pitchDegrees) || !Winshipping::Math::isFinite(yawDegrees) || !Winshipping::Math::isFinite(degreesPerCount) || degreesPerCount < 0.001 || degreesPerCount > 0.2) {
        reset();
        return {};
    }
    const double rawX = yawDegrees / degreesPerCount + xRemainder_;
    const double rawY = -pitchDegrees / degreesPerCount + yRemainder_;
    const int x = static_cast<int>(std::lround(std::clamp(rawX, -127.0, 127.0)));
    const int y = static_cast<int>(std::lround(std::clamp(rawY, -127.0, 127.0)));
    xRemainder_ = std::abs(rawX) <= 127.0 ? rawX - x : 0.0;
    yRemainder_ = std::abs(rawY) <= 127.0 ? rawY - y : 0.0;
    return {x, y};
}

void MouseMotion::reset() {
    xRemainder_ = 0.0;
    yRemainder_ = 0.0;
}
