#include "overlay/Projection.hpp"

#include "math/Finite.hpp"

#include <cmath>

namespace Winshipping::Overlay {

CameraRelativePoint cameraRelativePoint(const Vector3& world, const CameraView& camera) {
    constexpr double degreesToRadians = 0.017453292519943295769;
    const double pitch = camera.rotation.pitch * degreesToRadians;
    const double yaw = camera.rotation.yaw * degreesToRadians;
    const double sinPitch = std::sin(pitch);
    const double cosPitch = std::cos(pitch);
    const double sinYaw = std::sin(yaw);
    const double cosYaw = std::cos(yaw);
    const Vector3 delta{world.x - camera.location.x, world.y - camera.location.y, world.z - camera.location.z};
    const Vector3 forward{cosPitch * cosYaw, cosPitch * sinYaw, sinPitch};
    const Vector3 right{-sinYaw, cosYaw, 0.0};
    const Vector3 up{-sinPitch * cosYaw, -sinPitch * sinYaw, cosPitch};
    return CameraRelativePoint{delta.x * right.x + delta.y * right.y + delta.z * right.z, delta.x * up.x + delta.y * up.y + delta.z * up.z, delta.x * forward.x + delta.y * forward.y + delta.z * forward.z};
}

std::optional<std::pair<double, double>> worldToScreen(const Vector3& world, const CameraView& camera, std::uint16_t width, std::uint16_t height, std::optional<double>* cameraDepth) {
    if (!width || !height || !Math::isFinite(camera.fov) || camera.fov < 20.0 || camera.fov > 170.0) return std::nullopt;
    constexpr double degreesToRadians = 0.017453292519943295769;
    const CameraRelativePoint relative = cameraRelativePoint(world, camera);
    if (cameraDepth != nullptr) *cameraDepth = relative.depth;
    if (!Math::isFinite(relative.depth) || relative.depth <= 1.0) return std::nullopt;
    const double focal = static_cast<double>(width) * 0.5 / std::tan(camera.fov * degreesToRadians * 0.5);
    const double x = static_cast<double>(width) * 0.5 + relative.horizontal * focal / relative.depth;
    const double y = static_cast<double>(height) * 0.5 - relative.vertical * focal / relative.depth;
    if (!Math::isFinite(x) || !Math::isFinite(y)) return std::nullopt;
    return std::pair<double, double>{x, y};
}

}
