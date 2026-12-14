#pragma once

#include "overlay/Projection.hpp"

#include <optional>

namespace Winshipping::Ps4::Shell {

struct ActorBounds {
    Overlay::Vector3 origin{};
    Overlay::Vector3 extent{};
};

bool validActorBounds(const ActorBounds& bounds);
double horizontalBoundsClearance(const ActorBounds& first, const ActorBounds& second);
bool settledParkPosition(const Overlay::Vector3& planned, const Overlay::Vector3& actual, double maximumDropCentimeters);
std::optional<Overlay::Vector3> parkedVehicleDestination(const ActorBounds& vehicle, const Overlay::Vector3& vehicleRoot, const ActorBounds& chest);
std::optional<Overlay::Vector3> chestApproachDestination(const ActorBounds& pawn, const Overlay::Vector3& pawnRoot, const ActorBounds& chest, const Overlay::Vector3& chestRoot, const Overlay::Vector3& parkedVehicle);

}
