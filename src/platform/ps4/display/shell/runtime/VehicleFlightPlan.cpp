#include "platform/ps4/display/shell/runtime/VehicleFlightPlan.hpp"

#include <algorithm>
#include <cmath>

namespace Winshipping::Ps4::Shell {
namespace {

bool finite(Overlay::Vector3 value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z); }

double squared(Overlay::Vector3 value) { return value.x * value.x + value.y * value.y + value.z * value.z; }

double iterativeDistance(CannonFlightState& state, Overlay::Vector3 position, Overlay::Vector3 direction, std::uint32_t speedCentimetersPerSecond, std::uint64_t elapsedMicroseconds) {
    const double scheduled = static_cast<double>(speedCentimetersPerSecond) * static_cast<double>(elapsedMicroseconds) / 1000000.0;
    const double alignment = direction.x * state.lastDirection.x + direction.y * state.lastDirection.y + direction.z * state.lastDirection.z;
    const Overlay::Vector3 displacement{position.x - state.lastPosition.x, position.y - state.lastPosition.y, position.z - state.lastPosition.z};
    const double observed = std::max(0.0, displacement.x * state.lastDirection.x + displacement.y * state.lastDirection.y + displacement.z * state.lastDirection.z);
    state.distanceDebt = std::clamp((alignment >= 0.75 ? state.distanceDebt - observed : 0.0) + scheduled, 0.0, static_cast<double>(speedCentimetersPerSecond) * 0.2);
    state.lastPosition = position;
    state.lastDirection = direction;
    return state.distanceDebt;
}

}

bool planCannonFlight(CannonFlightState& state, std::uint64_t chest, Overlay::Vector3 position, Overlay::Vector3 chestPosition, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, Overlay::Vector3& velocity) {
    if (!chest || !nowMicroseconds || !validCannonFlightSpeed(speedCentimetersPerSecond) || !finite(position) || !finite(chestPosition)) return false;
    const Overlay::Vector3 delta{chestPosition.x - position.x, chestPosition.y - position.y, chestPosition.z - position.z};
    const double distanceSquared = squared(delta);
    if (!std::isfinite(distanceSquared) || distanceSquared > 25000.0 * 25000.0) return false;
    if (state.chest != chest || !state.lastTickMicroseconds || nowMicroseconds <= state.lastTickMicroseconds || nowMicroseconds - state.lastTickMicroseconds > 500000) {
        state = {};
        state.chest = chest;
        state.lastTickMicroseconds = nowMicroseconds;
        state.lastProgressMicroseconds = nowMicroseconds;
        state.lastPosition = position;
        state.bestDistanceSquared = distanceSquared;
    }
    const double remaining = std::sqrt(distanceSquared);
    if (!std::isfinite(remaining)) return false;
    const double maxSpeed = static_cast<double>(speedCentimetersPerSecond);
    velocity = remaining < 1.0 ? Overlay::Vector3{} : Overlay::Vector3{delta.x * maxSpeed / remaining, delta.y * maxSpeed / remaining, delta.z * maxSpeed / remaining};
    if (!finite(velocity) || squared(velocity) > maxSpeed * maxSpeed * 1.01) return false;
    state.lastPosition = position;
    state.lastTickMicroseconds = nowMicroseconds;
    if (distanceSquared + 10000.0 < state.bestDistanceSquared) { state.bestDistanceSquared = distanceSquared; state.lastProgressMicroseconds = nowMicroseconds; }
    return true;
}

bool planVehicleFly(CannonFlightState& state, Overlay::Vector3 direction, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, Overlay::Vector3& velocity) {
    if (!nowMicroseconds || !validCannonFlightSpeed(speedCentimetersPerSecond) || !finite(direction)) return false;
    const double length = std::sqrt(squared(direction));
    if (!std::isfinite(length) || length < 0.5 || length > 1.5) return false;
    if (!state.lastTickMicroseconds || nowMicroseconds <= state.lastTickMicroseconds || nowMicroseconds - state.lastTickMicroseconds > 500000) state = {};
    const double maxSpeed = static_cast<double>(speedCentimetersPerSecond);
    velocity = {direction.x * maxSpeed / length, direction.y * maxSpeed / length, direction.z * maxSpeed / length};
    if (!finite(velocity) || squared(velocity) > maxSpeed * maxSpeed * 1.01) return false;
    state.lastTickMicroseconds = nowMicroseconds;
    return true;
}

bool planIterativeTeleport(CannonFlightState& state, std::uint64_t chest, Overlay::Vector3 position, Overlay::Vector3 chestPosition, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, IterativeTeleportStep& step) {
    if (!chest || !nowMicroseconds || !validCannonFlightSpeed(speedCentimetersPerSecond) || !finite(position) || !finite(chestPosition)) return false;
    const Overlay::Vector3 delta{chestPosition.x - position.x, chestPosition.y - position.y, chestPosition.z - position.z};
    const double distanceSquared = squared(delta);
    if (!std::isfinite(distanceSquared) || distanceSquared > 25000.0 * 25000.0) return false;
    if (state.chest != chest || !state.lastTickMicroseconds || nowMicroseconds <= state.lastTickMicroseconds || nowMicroseconds - state.lastTickMicroseconds > 500000) {
        state = {};
        state.chest = chest;
        state.lastTickMicroseconds = nowMicroseconds > IterativeTeleportPeriodMicroseconds ? nowMicroseconds - IterativeTeleportPeriodMicroseconds : nowMicroseconds;
        state.lastProgressMicroseconds = nowMicroseconds;
        state.bestDistanceSquared = distanceSquared;
    }
    const double remaining = std::sqrt(distanceSquared);
    if (!std::isfinite(remaining)) return false;
    step = {};
    step.destination = position;
    step.arrived = remaining <= 5.0;
    if (!step.arrived) {
        const std::uint64_t elapsed = std::clamp<std::uint64_t>(nowMicroseconds - state.lastTickMicroseconds, 1000, IterativeTeleportPeriodMicroseconds * 4);
        const Overlay::Vector3 direction{delta.x / remaining, delta.y / remaining, delta.z / remaining};
        const double distance = std::min(remaining, iterativeDistance(state, position, direction, speedCentimetersPerSecond, elapsed));
        const double fraction = distance / remaining;
        step.destination = {position.x + delta.x * fraction, position.y + delta.y * fraction, position.z + delta.z * fraction};
        if (!finite(step.destination)) return false;
    }
    state.lastPosition = position;
    state.lastTickMicroseconds = nowMicroseconds;
    if (distanceSquared + 10000.0 < state.bestDistanceSquared) { state.bestDistanceSquared = distanceSquared; state.lastProgressMicroseconds = nowMicroseconds; }
    return true;
}

bool planIterativeVehicleFly(CannonFlightState& state, Overlay::Vector3 position, Overlay::Vector3 direction, std::uint32_t speedCentimetersPerSecond, std::uint64_t nowMicroseconds, IterativeTeleportStep& step) {
    if (!nowMicroseconds || !validCannonFlightSpeed(speedCentimetersPerSecond) || !finite(position) || !finite(direction)) return false;
    const double length = std::sqrt(squared(direction));
    if (!std::isfinite(length) || length < 0.5 || length > 1.5) return false;
    if (!state.lastTickMicroseconds || nowMicroseconds <= state.lastTickMicroseconds || nowMicroseconds - state.lastTickMicroseconds > 500000) {
        state = {};
        state.lastTickMicroseconds = nowMicroseconds > IterativeTeleportPeriodMicroseconds ? nowMicroseconds - IterativeTeleportPeriodMicroseconds : nowMicroseconds;
    }
    const std::uint64_t elapsed = std::clamp<std::uint64_t>(nowMicroseconds - state.lastTickMicroseconds, 1000, IterativeTeleportPeriodMicroseconds * 4);
    const Overlay::Vector3 normalized{direction.x / length, direction.y / length, direction.z / length};
    const double distance = iterativeDistance(state, position, normalized, speedCentimetersPerSecond, elapsed);
    step = {{position.x + direction.x * distance / length, position.y + direction.y * distance / length, position.z + direction.z * distance / length}, false};
    if (!finite(step.destination)) return false;
    state.lastPosition = position;
    state.lastTickMicroseconds = nowMicroseconds;
    return true;
}

std::chrono::steady_clock::time_point nextIterativeTeleportDeadline(std::chrono::steady_clock::time_point previous, std::chrono::steady_clock::time_point now) {
    const auto period = std::chrono::microseconds(IterativeTeleportPeriodMicroseconds);
    if (previous == std::chrono::steady_clock::time_point{}) return now + period;
    if (now < previous) return previous;
    return previous + period * (1 + (now - previous) / period);
}

bool shouldIgnoreStaticObstacles(double distanceSquared, bool currentlyIgnored) {
    if (!std::isfinite(distanceSquared) || distanceSquared < 0.0) return false;
    return distanceSquared > (currentlyIgnored ? 400.0 * 400.0 : 600.0 * 600.0);
}


}
