#include "platform/ps4/display/shell/runtime/CannonParkingPlan.hpp"

#include <cassert>
#include <cmath>
#include <limits>

using Winshipping::Overlay::Vector3;
using namespace Winshipping::Ps4::Shell;

int main() {
    const ActorBounds vehicle{{1000.0, 0.0, 150.0}, {275.0, 254.0, 149.0}};
    const Vector3 root{1000.0, 0.0, 50.0};
    const ActorBounds chest{{0.0, 0.0, 50.0}, {56.0, 55.0, 35.0}};
    const Vector3 rearExit{-120.0, 0.0, 84.0};
    for (const double currentYaw : {-40.1935, 0.0, 90.0, 180.0}) {
        for (const double chestYaw : {0.0, 45.0, 90.0, 143.4375, 180.0}) {
            const auto plan = planCannonParking(vehicle, root, currentYaw, chest, Vector3{0.0, 0.0, 0.0}, chestYaw, rearExit);
            assert(plan);
            assert(__builtin_fabs(std::hypot(plan->predictedExit.x, plan->predictedExit.y) - 115.0) < 1e-6);
            assert(std::hypot(plan->rootLocation.x, plan->rootLocation.y) >= 200.0);
            assert(__builtin_fabs(std::remainder(plan->yawDegrees - chestYaw - 90.0, 360.0)) < 1e-9);
            const double angle = (chestYaw + 90.0) * 3.14159265358979323846 / 180.0;
            const double yaw = plan->yawDegrees * 3.14159265358979323846 / 180.0;
            const double forwardX = std::cos(yaw);
            const double forwardY = std::sin(yaw);
            const double exitX = std::cos(yaw) * rearExit.x - std::sin(yaw) * rearExit.y;
            const double exitY = std::sin(yaw) * rearExit.x + std::cos(yaw) * rearExit.y;
            assert(forwardX * std::cos(angle) + forwardY * std::sin(angle) > 0.99);
            assert(exitX * std::cos(angle) + exitY * std::sin(angle) < -119.0);
            assert(plan->rootLocation.z == 64.0);
        }
    }
    const ActorBounds observedVehicle{{-225583.7665, -215413.3219, 2012.3976}, {275.0316, 254.2276, 149.4341}};
    const Vector3 observedRoot{-225580.0533, -215416.4890, 1912.7236};
    const ActorBounds observedChest{{-227309.6242, -213636.4926, 1956.6249}, {55.6659, 54.6380, 35.3731}};
    const Vector3 observedChestRoot{-227312.0, -213640.0, 1921.0};
    const auto observed = planCannonParking(observedVehicle, observedRoot, -40.1935, observedChest, observedChestRoot, 143.4375, Vector3{-128.56, 0.0, 84.11});
    assert(observed && cannonExitWithinReach(observed->rootLocation, observed->yawDegrees, observedChestRoot, observedChest, Vector3{-128.56, 0.0, 84.11}));
    assert(__builtin_fabs(std::hypot(observed->rootLocation.x - observedChestRoot.x, observed->rootLocation.y - observedChestRoot.y) - 243.56) < 1e-6);
    const double observedYaw = 143.4375 * 3.14159265358979323846 / 180.0;
    const double frontX = -std::sin(observedYaw);
    const double frontY = std::cos(observedYaw);
    assert((-89.56 * frontX - 121.47 * frontY) > 150.0);
    assert(__builtin_fabs((observed->predictedExit.x - observedChestRoot.x) * frontX + (observed->predictedExit.y - observedChestRoot.y) * frontY - 115.0) < 1e-6);
    assert(__builtin_fabs((observed->predictedExit.x - observedChestRoot.x) * std::cos(observedYaw) + (observed->predictedExit.y - observedChestRoot.y) * std::sin(observedYaw)) < 1e-6);
    const ActorBounds offsetVehicle{{1020.0, -30.0, 150.0}, {300.0, 180.0, 149.0}};
    const auto rotated = planCannonParking(offsetVehicle, root, 0.0, chest, Vector3{0.0, 0.0, 0.0}, -45.0, rearExit);
    assert(rotated);
    const double diagonal = std::sqrt(0.5);
    assert(__builtin_fabs(rotated->conservativeBounds.extent.x - 480.0 * diagonal) < 1e-9);
    assert(__builtin_fabs(rotated->conservativeBounds.extent.y - 480.0 * diagonal) < 1e-9);
    assert(__builtin_fabs(rotated->conservativeBounds.origin.x - rotated->rootLocation.x - 50.0 * diagonal) < 1e-9);
    assert(__builtin_fabs(rotated->conservativeBounds.origin.y - rotated->rootLocation.y - (-10.0 * diagonal)) < 1e-9);
    assert(cannonExitWithinReach(rotated->rootLocation, rotated->yawDegrees, Vector3{0.0, 0.0, 0.0}, chest, rearExit));
    assert(!planCannonParking(vehicle, root, 0.0, ActorBounds{{1000.0, 0.0, 50.0}, chest.extent}, Vector3{1000.0, 0.0, 0.0}, 0.0, rearExit));
    assert(!planCannonParking(vehicle, root, 0.0, chest, Vector3{0.0, 0.0, 0.0}, 0.0, Vector3{120.0, 0.0, 84.0}));
    assert(!planCannonParking(vehicle, root, 0.0, chest, Vector3{0.0, 0.0, 0.0}, 0.0, Vector3{-20.0, 0.0, 84.0}));
    assert(!planCannonParking(vehicle, root, std::numeric_limits<double>::quiet_NaN(), chest, Vector3{0.0, 0.0, 0.0}, 0.0, rearExit));
    assert(!planCannonParking(vehicle, root, 0.0, chest, Vector3{0.0, 0.0, 0.0}, std::numeric_limits<double>::quiet_NaN(), rearExit));
    assert(!planCannonParking(ActorBounds{{10000.0, 0.0, 150.0}, {1900.0, 1900.0, 149.0}}, Vector3{10000.0, 0.0, 50.0}, -45.0, chest, Vector3{0.0, 0.0, 0.0}, 0.0, rearExit));
}
