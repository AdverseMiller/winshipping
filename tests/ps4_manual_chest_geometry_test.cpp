#include "platform/ps4/display/shell/runtime/ManualChestGeometry.hpp"

#include <cassert>
#include <cmath>
#include <limits>

using Winshipping::Overlay::Vector3;
using namespace Winshipping::Ps4::Shell;

int main() {
    const ActorBounds car{{0, 0, 100}, {250, 120, 100}};
    const ActorBounds chest{{1000, 0, 50}, {60, 60, 50}};
    const auto destination = parkedVehicleDestination(car, Vector3{0, 0, 50}, chest);
    assert(destination && destination->x < 500 && destination->z == 50);
    const ActorBounds parked{{destination->x, destination->y, destination->z + 50}, car.extent};
    assert(horizontalBoundsClearance(parked, chest) >= 400.0);
    const ActorBounds diagonalChest{{1000, 1000, 50}, {60, 60, 50}};
    const auto diagonalDestination = parkedVehicleDestination(car, Vector3{0, 0, 50}, diagonalChest);
    assert(diagonalDestination);
    const ActorBounds diagonalParked{{diagonalDestination->x, diagonalDestination->y, diagonalDestination->z + 50}, car.extent};
    assert(horizontalBoundsClearance(diagonalParked, diagonalChest) >= 400.0);
    const ActorBounds largeVehicle{{0, 0, 250}, {700, 250, 250}};
    const auto largeDestination = parkedVehicleDestination(largeVehicle, Vector3{0, 0, 100}, chest);
    assert(largeDestination && largeDestination->x < destination->x);
    const ActorBounds pawn{{parked.origin.x, 0, 100}, {40, 40, 90}};
    const auto approach = chestApproachDestination(pawn, Vector3{parked.origin.x, 0, 10}, chest, Vector3{1000, 0, 0}, parked.origin);
    assert(approach && std::hypot(approach->x - 1000.0, approach->y, approach->z) <= 195.0);
    assert(std::hypot(approach->x - 1000.0, approach->y) == 115.0);
    const ActorBounds liveChest{{0, 0, 35}, {55, 54, 35}};
    const ActorBounds livePawn{{-800, 600, 80}, {49, 49, 87}};
    const auto liveApproach = chestApproachDestination(livePawn, Vector3{-800, 600, 75}, liveChest, Vector3{0, 0, 0}, Vector3{-800, 600, 0});
    assert(liveApproach && std::hypot(liveApproach->x, liveApproach->y, liveApproach->z) <= 195.0);
    assert(std::hypot(liveApproach->x, liveApproach->y) == 115.0 && liveApproach->z == 96.0);
    const ActorBounds measuredChest{{-227309.6242, -213636.4926, 1956.6249}, {55.6659, 54.6380, 35.3731}};
    const ActorBounds measuredPawn{{-228100.5965, -213055.3478, 2001.9040}, {49.1071, 48.9890, 87.0219}};
    const auto measuredApproach = chestApproachDestination(measuredPawn, Vector3{-228093.9309, -213054.8122, 1996.8342}, measuredChest, Vector3{-227312.0, -213640.0, 1921.0}, Vector3{-227718.2470, -214187.4321, 1912.7245});
    assert(measuredApproach && std::hypot(measuredApproach->x + 227381.0640, measuredApproach->y + 213730.3755) < 5.0);
    assert(measuredApproach && __builtin_fabs(measuredApproach->z - 2016.9678) < 1.0);
    const Vector3 plannedPark{-227731.5764, -214205.3909, 1971.0121};
    assert(settledParkPosition(plannedPark, Vector3{-227731.5765, -214205.3909, 1914.1834}, 100.0));
    assert(!settledParkPosition(plannedPark, Vector3{-227701.0, -214205.3909, 1914.1834}, 100.0));
    assert(!settledParkPosition(plannedPark, Vector3{-227731.5765, -214205.3909, 1830.0}, 125.0));
    const Vector3 matchPlanned{-3979.98, 35374.89, 2115.26};
    const Vector3 matchSettled{-3980.57, 35372.8, 2013.25};
    assert(!settledParkPosition(matchPlanned, matchSettled, 100.0));
    assert(settledParkPosition(matchPlanned, matchSettled, 125.0));
    assert(settledParkPosition(Vector3{0, 0, 300}, Vector3{0, 0, 100}, 200.0));
    assert(!settledParkPosition(Vector3{0, 0, 300}, Vector3{0, 0, 99}, 200.0));
    assert(!parkedVehicleDestination(car, Vector3{0, 0, 50}, ActorBounds{{0, 0, 50}, {60, 60, 50}}));
    assert(!parkedVehicleDestination(car, Vector3{0, 0, 50}, ActorBounds{{1000, 0, 50}, {0, 60, 50}}));
    assert(!parkedVehicleDestination(car, Vector3{0, 0, 50}, ActorBounds{{std::numeric_limits<double>::quiet_NaN(), 0, 50}, {60, 60, 50}}));
    const auto unreachable = chestApproachDestination(pawn, Vector3{0, 0, 0}, ActorBounds{{1000, 0, 50}, {500, 500, 50}}, Vector3{1000, 0, 0}, Vector3{0, 0, 0});
    assert(!unreachable);
}
