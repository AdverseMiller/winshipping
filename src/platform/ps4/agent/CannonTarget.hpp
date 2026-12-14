#pragma once

#include "overlay/Projection.hpp"
#include "platform/ps4/agent/CommandWire.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Agent {

struct Rotator {
    double pitch{};
    double yaw{};
    double roll{};
};

struct CannonTarget {
    std::uint64_t imageBase{};
    std::uint64_t world{};
    std::uint64_t gameState{};
    std::uint64_t viewport{};
    std::uint64_t controller{};
    std::uint64_t pawn{};
    std::uint64_t vehicle{};
    std::uint64_t chest{};
    std::uint64_t chestClass{};
    std::uint64_t vehicleClass{};
    std::uint64_t setLocationFunction{};
    std::uint64_t physicsComponent{};
    std::uint64_t setVelocityFunction{};
    std::uint64_t setAngularDampingFunction{};
    std::uint64_t setCollisionResponseFunction{};
    bool cannonVehicle{};
    bool rareChest{};
    bool characterVehicle{};
    bool testMode{};
    Overlay::Vector3 chestLocation{};
    Overlay::Vector3 location{};
    Rotator rotation{};
};

bool validTarget(const CannonTarget& target);
double distanceSquared(const Overlay::Vector3& first, const Overlay::Vector3& second);
Overlay::Vector3 testTeleportDestination(const Overlay::Vector3& vehicle, const Overlay::Vector3& chest);

}
