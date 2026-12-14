#include "platform/ps4/display/shell/runtime/CannonParkingPlan.hpp"

#include <cmath>

namespace Winshipping::Ps4::Shell {
namespace {

constexpr double Pi = 3.14159265358979323846;
constexpr double DegreesToRadians = Pi / 180.0;
constexpr double RadiansToDegrees = 180.0 / Pi;
constexpr double ChestFrontYawOffsetDegrees = 90.0;
constexpr double ExitDistanceCentimeters = 115.0;

bool finitePoint(const Overlay::Vector3& point) { return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }

}

bool cannonExitWithinReach(const Overlay::Vector3& vehicleRoot, double vehicleYawDegrees, const Overlay::Vector3& chestRoot, const ActorBounds& chest, const Overlay::Vector3& exitOffsetLocal) {
    if (!finitePoint(vehicleRoot) || !finitePoint(chestRoot) || !finitePoint(exitOffsetLocal) || !validActorBounds(chest) || !std::isfinite(vehicleYawDegrees) || __builtin_fabs(vehicleYawDegrees) > 3600.0) return false;
    const double yaw = vehicleYawDegrees * DegreesToRadians;
    const double exitX = vehicleRoot.x + std::cos(yaw) * exitOffsetLocal.x - std::sin(yaw) * exitOffsetLocal.y;
    const double exitY = vehicleRoot.y + std::sin(yaw) * exitOffsetLocal.x + std::cos(yaw) * exitOffsetLocal.y;
    const double distance = std::hypot(exitX - chestRoot.x, exitY - chestRoot.y);
    return std::isfinite(distance) && distance >= 105.0 && distance <= 160.0;
}

std::optional<CannonParkingPlan> planCannonParking(const ActorBounds& vehicle, const Overlay::Vector3& vehicleRoot, double currentVehicleYawDegrees, const ActorBounds& chest, const Overlay::Vector3& chestRoot, double chestYawDegrees, const Overlay::Vector3& exitOffsetLocal) {
    if (!validActorBounds(vehicle) || !validActorBounds(chest) || !finitePoint(vehicleRoot) || !finitePoint(chestRoot) || !finitePoint(exitOffsetLocal) || !std::isfinite(currentVehicleYawDegrees) || !std::isfinite(chestYawDegrees) || __builtin_fabs(currentVehicleYawDegrees) > 3600.0 || __builtin_fabs(chestYawDegrees) > 3600.0) return std::nullopt;
    if (vehicle.extent.x > 500.0 || vehicle.extent.y > 500.0 || chest.extent.x > 150.0 || chest.extent.y > 150.0 || std::hypot(chest.origin.x - chestRoot.x, chest.origin.y - chestRoot.y) > 20.0) return std::nullopt;
    if (std::hypot(vehicleRoot.x - chestRoot.x, vehicleRoot.y - chestRoot.y) < 150.0) return std::nullopt;
    const double exitDistance = std::hypot(exitOffsetLocal.x, exitOffsetLocal.y);
    if (!std::isfinite(exitDistance) || exitDistance < 100.0 || exitDistance > 160.0 || -exitOffsetLocal.x / exitDistance < 0.95 || __builtin_fabs(exitOffsetLocal.z) > 250.0) return std::nullopt;
    const double angle = (chestYawDegrees + ChestFrontYawOffsetDegrees) * DegreesToRadians;
    const double normalX = std::cos(angle);
    const double normalY = std::sin(angle);
    const double yaw = std::remainder((angle + Pi - std::atan2(exitOffsetLocal.y, exitOffsetLocal.x)) * RadiansToDegrees, 360.0);
    const double delta = std::remainder(yaw - currentVehicleYawDegrees, 360.0) * DegreesToRadians;
    const double cosine = std::cos(delta);
    const double sine = std::sin(delta);
    const double centerX = vehicle.origin.x - vehicleRoot.x;
    const double centerY = vehicle.origin.y - vehicleRoot.y;
    const double centerOffset = std::hypot(centerX, centerY);
    if (!std::isfinite(normalX) || !std::isfinite(normalY) || !std::isfinite(yaw) || !std::isfinite(cosine) || !std::isfinite(sine) || !std::isfinite(centerOffset) || centerOffset > 2000.0) return std::nullopt;
    const double rotatedCenterX = cosine * centerX - sine * centerY;
    const double rotatedCenterY = sine * centerX + cosine * centerY;
    const double rotatedExtentX = __builtin_fabs(cosine) * vehicle.extent.x + __builtin_fabs(sine) * vehicle.extent.y;
    const double rotatedExtentY = __builtin_fabs(sine) * vehicle.extent.x + __builtin_fabs(cosine) * vehicle.extent.y;
    if (!std::isfinite(rotatedCenterX) || !std::isfinite(rotatedCenterY) || !std::isfinite(rotatedExtentX) || !std::isfinite(rotatedExtentY) || rotatedExtentX <= 1.0 || rotatedExtentY <= 1.0 || rotatedExtentX >= 2000.0 || rotatedExtentY >= 2000.0) return std::nullopt;
    const double exitX = std::cos(yaw * DegreesToRadians) * exitOffsetLocal.x - std::sin(yaw * DegreesToRadians) * exitOffsetLocal.y;
    const double exitY = std::sin(yaw * DegreesToRadians) * exitOffsetLocal.x + std::cos(yaw * DegreesToRadians) * exitOffsetLocal.y;
    const Overlay::Vector3 root{chestRoot.x + normalX * ExitDistanceCentimeters - exitX, chestRoot.y + normalY * ExitDistanceCentimeters - exitY, chest.origin.z - chest.extent.z + vehicleRoot.z - vehicle.origin.z + vehicle.extent.z};
    const ActorBounds projected{{root.x + rotatedCenterX, root.y + rotatedCenterY, root.z + vehicle.origin.z - vehicleRoot.z}, {rotatedExtentX, rotatedExtentY, vehicle.extent.z}};
    const Overlay::Vector3 predictedExit{root.x + exitX, root.y + exitY, root.z + exitOffsetLocal.z};
    if (!finitePoint(root) || !validActorBounds(projected) || !cannonExitWithinReach(root, yaw, chestRoot, chest, exitOffsetLocal) || std::hypot(root.x - chestRoot.x, root.y - chestRoot.y) < 200.0) return std::nullopt;
    return CannonParkingPlan{root, yaw, projected, predictedExit};
}

}
