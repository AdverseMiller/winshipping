#pragma once

#include "overlay/Projection.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace Winshipping::Ps4::Shell {

struct CannonNoSweepStep {
    Overlay::Vector3 destination{};
    double remainingCentimeters{};
    bool arrived{};
};

inline std::optional<CannonNoSweepStep> planCannonNoSweepStep(const Overlay::Vector3& position, const Overlay::Vector3& chest, double maximumStepCentimeters = 75.0, double stopDistanceCentimeters = 500.0) {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) || !std::isfinite(chest.x) || !std::isfinite(chest.y) || !std::isfinite(chest.z) || maximumStepCentimeters <= 0.0 || stopDistanceCentimeters < 0.0) return std::nullopt;
    const double dx = chest.x - position.x;
    const double dy = chest.y - position.y;
    const double distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance > 2500000.0) return std::nullopt;
    if (distance <= stopDistanceCentimeters) return CannonNoSweepStep{position, distance, true};
    const double step = std::min(maximumStepCentimeters, distance - stopDistanceCentimeters);
    const Overlay::Vector3 destination{position.x + dx / distance * step, position.y + dy / distance * step, position.z};
    return CannonNoSweepStep{destination, distance - step, false};
}

}
