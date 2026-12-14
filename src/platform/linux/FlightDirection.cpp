#include "platform/linux/FlightDirection.hpp"

#include <cmath>

namespace Winshipping::Linux {

std::optional<Overlay::Vector3> cameraRelativeFlightDirection(FlightAxes axes, double yawDegrees) {
    if (!std::isfinite(yawDegrees) || axes.forward < -1 || axes.forward > 1 || axes.right < -1 || axes.right > 1 || axes.vertical < -1 || axes.vertical > 1) return std::nullopt;
    const double yaw = std::remainder(yawDegrees, 360.0) * 0.017453292519943295;
    const double forward = static_cast<double>(axes.forward);
    const double right = static_cast<double>(axes.right);
    const double vertical = static_cast<double>(axes.vertical);
    Overlay::Vector3 direction{forward * std::cos(yaw) - right * std::sin(yaw), forward * std::sin(yaw) + right * std::cos(yaw), vertical};
    const double length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
    if (!std::isfinite(length)) return std::nullopt;
    if (length == 0.0) return direction;
    direction.x /= length;
    direction.y /= length;
    direction.z /= length;
    return direction;
}

}
