#include "aim/AimFov.hpp"
#include "math/Finite.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <system_error>

namespace Winshipping::Aim {
namespace {

constexpr double DegreesToRadians = 0.017453292519943295769;
constexpr double RadiansToDegrees = 57.295779513082320877;

}

std::optional<std::uint16_t> parseFovDegrees(std::string_view value) {
    if (value.empty()) return std::nullopt;
    unsigned parsed{};
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed < MinimumFovDegrees || parsed > MaximumFovDegrees) return std::nullopt;
    return static_cast<std::uint16_t>(parsed);
}

double angularDistanceDegrees(double cameraPitch, double cameraYaw, double targetPitch, double targetYaw) {
    if (!Winshipping::Math::isFinite(cameraPitch) || !Winshipping::Math::isFinite(cameraYaw) || !Winshipping::Math::isFinite(targetPitch) || !Winshipping::Math::isFinite(targetYaw)) return -1.0;
    const double cameraPitchRadians = cameraPitch * DegreesToRadians;
    const double targetPitchRadians = targetPitch * DegreesToRadians;
    const double yawDeltaRadians = (targetYaw - cameraYaw) * DegreesToRadians;
    const double dot = std::sin(cameraPitchRadians) * std::sin(targetPitchRadians) + std::cos(cameraPitchRadians) * std::cos(targetPitchRadians) * std::cos(yawDeltaRadians);
    return std::acos(std::clamp(dot, -1.0, 1.0)) * RadiansToDegrees;
}

bool withinFov(double angularDistance, std::uint16_t fullFovDegrees) {
    return fullFovDegrees >= MinimumFovDegrees && fullFovDegrees <= MaximumFovDegrees && Winshipping::Math::isFinite(angularDistance) && angularDistance >= 0.0 && angularDistance <= static_cast<double>(fullFovDegrees) * 0.5 + 1e-9;
}

std::optional<int> projectedFovCircleRadius(std::uint16_t fullFovDegrees, double cameraFovDegrees, unsigned width, unsigned height) {
    if (fullFovDegrees < MinimumFovDegrees || fullFovDegrees > MaximumFovDegrees || !width || !height || !Winshipping::Math::isFinite(cameraFovDegrees) || cameraFovDegrees < 20.0 || cameraFovDegrees > 170.0) return std::nullopt;
    const double maximumRadius = std::hypot(static_cast<double>(width) * 0.5, static_cast<double>(height) * 0.5);
    const double halfAngle = static_cast<double>(fullFovDegrees) * 0.5;
    if (halfAngle >= 90.0) return std::max(1, static_cast<int>(std::lround(maximumRadius)));
    const double focalLength = static_cast<double>(width) * 0.5 / std::tan(cameraFovDegrees * DegreesToRadians * 0.5);
    const double radius = std::min(maximumRadius, focalLength * std::tan(halfAngle * DegreesToRadians));
    if (!Winshipping::Math::isFinite(radius)) return std::nullopt;
    return std::max(1, static_cast<int>(std::lround(radius)));
}

}
