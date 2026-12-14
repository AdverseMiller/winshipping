#include "platform/ps4/display/shell/runtime/ManualChestGeometry.hpp"

#include <algorithm>
#include <cmath>

namespace Winshipping::Ps4::Shell {
namespace {

bool finitePoint(const Overlay::Vector3& point) { return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }

double support(const Overlay::Vector3& extent, double x, double y) { return __builtin_fabs(x) * extent.x + __builtin_fabs(y) * extent.y; }

}

bool validActorBounds(const ActorBounds& bounds) {
    return finitePoint(bounds.origin) && finitePoint(bounds.extent) && bounds.extent.x > 1.0 && bounds.extent.y > 1.0 && bounds.extent.z > 1.0 && bounds.extent.x < 2000.0 && bounds.extent.y < 2000.0 && bounds.extent.z < 2000.0;
}

double horizontalBoundsClearance(const ActorBounds& first, const ActorBounds& second) {
    if (!validActorBounds(first) || !validActorBounds(second)) return -1.0;
    const double x = std::max(0.0, __builtin_fabs(first.origin.x - second.origin.x) - first.extent.x - second.extent.x);
    const double y = std::max(0.0, __builtin_fabs(first.origin.y - second.origin.y) - first.extent.y - second.extent.y);
    return std::hypot(x, y);
}

bool settledParkPosition(const Overlay::Vector3& planned, const Overlay::Vector3& actual, double maximumDropCentimeters) {
    if (!finitePoint(planned) || !finitePoint(actual) || !std::isfinite(maximumDropCentimeters) || maximumDropCentimeters < 0.0 || maximumDropCentimeters > 200.0) return false;
    const double dx = actual.x - planned.x;
    const double dy = actual.y - planned.y;
    const double dz = actual.z - planned.z;
    return dx * dx + dy * dy <= 25.0 * 25.0 && dz >= -maximumDropCentimeters && dz <= 25.0;
}

std::optional<Overlay::Vector3> parkedVehicleDestination(const ActorBounds& vehicle, const Overlay::Vector3& vehicleRoot, const ActorBounds& chest) {
    if (!validActorBounds(vehicle) || !validActorBounds(chest) || !finitePoint(vehicleRoot)) return std::nullopt;
    const double dx = vehicle.origin.x - chest.origin.x;
    const double dy = vehicle.origin.y - chest.origin.y;
    const double distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance < 50.0) return std::nullopt;
    const double x = dx / distance;
    const double y = dy / distance;
    const double offset = support(chest.extent, x, y) + support(vehicle.extent, x, y) + 500.0;
    const Overlay::Vector3 root{chest.origin.x + x * offset - (vehicle.origin.x - vehicleRoot.x), chest.origin.y + y * offset - (vehicle.origin.y - vehicleRoot.y), chest.origin.z - chest.extent.z + (vehicleRoot.z - vehicle.origin.z + vehicle.extent.z)};
    const ActorBounds projected{{root.x + vehicle.origin.x - vehicleRoot.x, root.y + vehicle.origin.y - vehicleRoot.y, root.z + vehicle.origin.z - vehicleRoot.z}, vehicle.extent};
    if (!finitePoint(root) || horizontalBoundsClearance(projected, chest) < 400.0) return std::nullopt;
    return root;
}

std::optional<Overlay::Vector3> chestApproachDestination(const ActorBounds& pawn, const Overlay::Vector3& pawnRoot, const ActorBounds& chest, const Overlay::Vector3& chestRoot, const Overlay::Vector3& parkedVehicle) {
    if (!validActorBounds(pawn) || !validActorBounds(chest) || !finitePoint(pawnRoot) || !finitePoint(chestRoot) || !finitePoint(parkedVehicle)) return std::nullopt;
    if (pawn.extent.x > 100.0 || pawn.extent.y > 100.0 || pawn.extent.z > 150.0 || chest.extent.x > 150.0 || chest.extent.y > 150.0 || chest.extent.z > 150.0 || std::hypot(pawn.origin.x - pawnRoot.x, pawn.origin.y - pawnRoot.y) > 100.0 || __builtin_fabs(pawn.origin.z - pawnRoot.z) > 150.0 || std::hypot(chest.origin.x - chestRoot.x, chest.origin.y - chestRoot.y) > 100.0 || __builtin_fabs(chest.origin.z - chestRoot.z) > 150.0) return std::nullopt;
    const double dx = parkedVehicle.x - chestRoot.x;
    const double dy = parkedVehicle.y - chestRoot.y;
    const double distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance < 50.0) return std::nullopt;
    const double x = dx / distance;
    const double y = dy / distance;
    const Overlay::Vector3 root{chestRoot.x + x * 115.0, chestRoot.y + y * 115.0, chestRoot.z + pawn.extent.z + 9.0};
    if (!finitePoint(root) || std::hypot(root.x - chestRoot.x, root.y - chestRoot.y, root.z - chestRoot.z) > 195.0) return std::nullopt;
    return root;
}

}
