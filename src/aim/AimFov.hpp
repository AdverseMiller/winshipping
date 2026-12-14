#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace Winshipping::Aim {

inline constexpr std::uint16_t DefaultFovDegrees = 60;
inline constexpr std::uint16_t MinimumFovDegrees = 1;
inline constexpr std::uint16_t MaximumFovDegrees = 360;

std::optional<std::uint16_t> parseFovDegrees(std::string_view value);
double angularDistanceDegrees(double cameraPitch, double cameraYaw, double targetPitch, double targetYaw);
bool withinFov(double angularDistance, std::uint16_t fullFovDegrees);
std::optional<int> projectedFovCircleRadius(std::uint16_t fullFovDegrees, double cameraFovDegrees, unsigned width, unsigned height);

}
