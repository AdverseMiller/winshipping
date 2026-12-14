#pragma once

#include <cstdint>
#include <optional>
#include <utility>

namespace Winshipping::Overlay {

struct Vector3 {
    double x{};
    double y{};
    double z{};
};

struct Rotator {
    double pitch{};
    double yaw{};
    double roll{};
};

struct CameraView {
    Vector3 location;
    Rotator rotation;
    double fov{};
};

struct CameraRelativePoint {
    double horizontal{};
    double vertical{};
    double depth{};
};

CameraRelativePoint cameraRelativePoint(const Vector3& world, const CameraView& camera);
std::optional<std::pair<double, double>> worldToScreen(const Vector3& world, const CameraView& camera, std::uint16_t width, std::uint16_t height, std::optional<double>* cameraDepth = nullptr);

}
