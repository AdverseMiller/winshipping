#pragma once

#include "overlay/Projection.hpp"

#include <chrono>
#include <cstdint>

namespace Winshipping::Ps4::Shell {

inline constexpr std::uint32_t DefaultCannonFlightSpeedCentimetersPerSecond = 800;
inline constexpr std::uint32_t MinimumCannonFlightSpeedCentimetersPerSecond = 100;
inline constexpr std::uint32_t MaximumCannonFlightSpeedCentimetersPerSecond = 15000;
inline constexpr std::uint64_t IterativeTeleportPeriodMicroseconds = 50000;

struct CannonFlightState {
    Overlay::Vector3 lastPosition{};
    Overlay::Vector3 lastDirection{};
    std::uint64_t lastTickMicroseconds{};
    std::uint64_t lastProgressMicroseconds{};
    double bestDistanceSquared{};
    double distanceDebt{};
    std::uint64_t chest{};
};

struct IterativeTeleportStep {
    Overlay::Vector3 destination{};
    bool arrived{};
};

inline constexpr bool validCannonFlightSpeed(std::uint64_t centimetersPerSecond) { return centimetersPerSecond >= MinimumCannonFlightSpeedCentimetersPerSecond && centimetersPerSecond <= MaximumCannonFlightSpeedCentimetersPerSecond; }
bool planCannonFlight(CannonFlightState& state, std::uint64_t chest, Overlay::Vector3 position, Overlay::Vector3 chestPosition, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, Overlay::Vector3& velocity);
bool planVehicleFly(CannonFlightState& state, Overlay::Vector3 direction, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, Overlay::Vector3& velocity);
bool planIterativeTeleport(CannonFlightState& state, std::uint64_t chest, Overlay::Vector3 position, Overlay::Vector3 chestPosition, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, IterativeTeleportStep& step);
bool planIterativeVehicleFly(CannonFlightState& state, Overlay::Vector3 position, Overlay::Vector3 direction, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, IterativeTeleportStep& step);
std::chrono::steady_clock::time_point nextIterativeTeleportDeadline(std::chrono::steady_clock::time_point previous, std::chrono::steady_clock::time_point now);
bool shouldIgnoreStaticObstacles(double distanceSquared, bool currentlyIgnored);

}
