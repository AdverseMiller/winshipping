#include "platform/ps4/agent/CannonTarget.hpp"

#include <cmath>

namespace Winshipping::Ps4::Agent {
namespace {

bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }
bool coordinate(double value) { return std::isfinite(value) && __builtin_fabs(value) < 1e8; }

}

double distanceSquared(const Overlay::Vector3& first, const Overlay::Vector3& second) {
    const double dx = first.x - second.x;
    const double dy = first.y - second.y;
    const double dz = first.z - second.z;
    return dx * dx + dy * dy + dz * dz;
}

bool validTarget(const CannonTarget& target) {
    return pointer(target.imageBase) && pointer(target.world) && pointer(target.gameState) && pointer(target.viewport) && pointer(target.controller) && pointer(target.pawn) && pointer(target.vehicle) && pointer(target.chest) && pointer(target.vehicleClass) && pointer(target.chestClass) && (pointer(target.setLocationFunction) || (pointer(target.physicsComponent) && pointer(target.setVelocityFunction))) && coordinate(target.chestLocation.x) && coordinate(target.chestLocation.y) && coordinate(target.chestLocation.z) && coordinate(target.location.x) && coordinate(target.location.y) && coordinate(target.location.z) && coordinate(target.rotation.pitch) && coordinate(target.rotation.yaw) && coordinate(target.rotation.roll);
}

Overlay::Vector3 testTeleportDestination(const Overlay::Vector3& vehicle, const Overlay::Vector3& chest) {
    const double dx = vehicle.x - chest.x;
    const double dy = vehicle.y - chest.y;
    const double distance = std::hypot(dx, dy);
    if (!std::isfinite(distance) || distance < 1.0) return {chest.x + 500.0, chest.y, chest.z};
    const double scale = 500.0 / distance;
    return {chest.x + dx * scale, chest.y + dy * scale, chest.z};
}

}
