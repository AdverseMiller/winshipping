#pragma once

#include "platform/ps4/display/shell/runtime/ManualChestGeometry.hpp"

#include <optional>

namespace Winshipping::Ps4::Shell {

struct CannonParkingPlan {
    Overlay::Vector3 rootLocation{};
    double yawDegrees{};
    ActorBounds conservativeBounds{};
    Overlay::Vector3 predictedExit{};
};

std::optional<CannonParkingPlan> planCannonParking(const ActorBounds& vehicle, const Overlay::Vector3& vehicleRoot, double currentVehicleYawDegrees, const ActorBounds& chest, const Overlay::Vector3& chestRoot, double chestYawDegrees, const Overlay::Vector3& exitOffsetLocal);
bool cannonExitWithinReach(const Overlay::Vector3& vehicleRoot, double vehicleYawDegrees, const Overlay::Vector3& chestRoot, const ActorBounds& chest, const Overlay::Vector3& exitOffsetLocal);

}
