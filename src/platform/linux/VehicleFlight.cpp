#include "platform/linux/VehicleFlight.hpp"

#include "platform/linux/Offsets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <optional>

namespace Winshipping::Linux {
namespace {

using Clock = std::chrono::steady_clock;
using Memory = Platform::Linux::LinuxDirectMemory;

struct SetVelocityArguments {
    Overlay::Vector3 velocity{};
    bool addToCurrent{};
    std::array<std::uint8_t, 3> padding{};
    std::uint32_t boneName{};
};

static_assert(sizeof(SetVelocityArguments) == 0x20);

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes(reinterpret_cast<std::uint8_t*>(&value), sizeof(value))) == 0; }
bool pointer(std::uint64_t value) { return value >= 0x10000 && value < 0x0000800000000000ULL && (value & 7) == 0; }
std::uint64_t micros(Clock::time_point time) { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(time.time_since_epoch()).count()); }
bool sameContext(const Call::CallContext& left, const Call::CallContext& right) { return left.pid == right.pid && left.processStartTime == right.processStartTime && left.imageBase == right.imageBase && left.world == right.world; }

std::vector<std::uint8_t> velocityParameters(Overlay::Vector3 velocity) {
    SetVelocityArguments arguments{};
    arguments.velocity = velocity;
    std::vector<std::uint8_t> bytes(sizeof(arguments));
    std::memcpy(bytes.data(), &arguments, bytes.size());
    return bytes;
}

/* Driver-only check is disabled pending a reliable live driver source.
bool currentDriver(std::uint64_t vehicle, std::uint64_t pawn, std::uint64_t& driver, std::string& error) {
    static const std::vector<std::uint8_t> parameters(sizeof(driver));
    const auto response = Call::bridge::Execute(vehicle, "FortAthenaVehicle", "GetDriver", parameters, pawn + Offsets::PlayerPawnCurrentVehicle, 500);
    if (!response.success) { error = response.error; return false; }
    if (response.result.parameters.size() != sizeof(driver)) { error = "GetDriver returned an unexpected parameter size"; return false; }
    std::memcpy(&driver, response.result.parameters.data(), sizeof(driver));
    return true;
}
*/

std::optional<Chests::LootChest> selectChest(const VehicleFlightInput& input, Overlay::Vector3 position, std::uint64_t preferred, std::uint64_t excluded) {
    std::optional<Chests::LootChest> best;
    double bestDistance = 25000.0 * 25000.0;
    for (const auto& chest : input.chests) {
        if (chest.actor == excluded) continue;
        const double dx = chest.x - position.x;
        const double dy = chest.y - position.y;
        const double dz = chest.z - position.z;
        const double distance = dx * dx + dy * dy + dz * dz;
        if (chest.actor == preferred) return chest;
        if (distance < bestDistance) { best = chest; bestDistance = distance; }
    }
    return best;
}

}

void VehicleFlight::reset() {
    memory_.reset();
    context_ = {};
    plan_ = {};
    activeVehicle_ = activeRoot_ = skippedChest_ = 0;
    skipUntil_ = nextCall_ = {};
    moving_ = directional_ = false;
    status_ = -4;
}

int VehicleFlight::tick(const VehicleFlightInput& input) {
    const auto now = input.updated;
    const bool enabled = input.chestFlight || input.directionalFlight;
    if (context_.pid && !sameContext(input.context, context_)) reset();
    if (!enabled) {
        if (moving_ && memory_ && activeRoot_ && activeVehicle_ == input.vehicle && sameContext(input.context, context_)) {
            std::uint64_t currentVehicle{};
            /* Driver-only stop gate is disabled.
            std::uint64_t driver{};
            std::string driverError;
            if (read(*memory_, input.pawn + Offsets::PlayerPawnCurrentVehicle, currentVehicle) && currentVehicle == activeVehicle_ && currentDriver(activeVehicle_, input.pawn, driver, driverError) && driver == input.pawn) moving_ = !Call::bridge::Execute(activeRoot_, "PrimitiveComponent", "SetPhysicsLinearVelocity", velocityParameters({}), activeVehicle_ + Offsets::ActorRootComponent, 500).success;
            */
            if (read(*memory_, input.pawn + Offsets::PlayerPawnCurrentVehicle, currentVehicle) && currentVehicle == activeVehicle_) moving_ = !Call::bridge::Execute(activeRoot_, "PrimitiveComponent", "SetPhysicsLinearVelocity", velocityParameters({}), activeVehicle_ + Offsets::ActorRootComponent, 500).success;
        }
        plan_ = {};
        status_ = 0;
        return status_;
    }
    if (!input.context.world || !pointer(input.controller) || !pointer(input.pawn) || !pointer(input.vehicle)) { status_ = input.context.world ? -5 : -4; return status_; }
    if (now < nextCall_) return status_;
    nextCall_ = now + std::chrono::milliseconds(50);
    if (!memory_) {
        std::string error;
        memory_ = Memory::attach(input.context.pid, error);
        if (!memory_ || memory_->startTime() != input.context.processStartTime) { memory_.reset(); status_ = -7; return status_; }
        context_ = input.context;
    }
    std::uint64_t pawn{};
    std::uint64_t vehicle{};
    std::uint64_t root{};
    if (!read(*memory_, input.controller + Offsets::PlayerControllerAcknowledgedPawn, pawn) || pawn != input.pawn || !read(*memory_, pawn + Offsets::PlayerPawnCurrentVehicle, vehicle) || vehicle != input.vehicle || !read(*memory_, vehicle + Offsets::ActorRootComponent, root) || !pointer(root)) { status_ = -5; plan_ = {}; moving_ = false; activeVehicle_ = activeRoot_ = 0; return status_; }
    /* Driver-only movement gate is disabled.
    std::uint64_t driver{};
    std::string driverError;
    if (!currentDriver(vehicle, pawn, driver, driverError)) {
        plan_ = {};
        status_ = -7;
        if (now >= nextErrorLog_) { std::cerr << "linux vehicle flight driver: " << driverError << '\n'; nextErrorLog_ = now + std::chrono::seconds(2); }
        return status_;
    }
    if (driver != pawn) { plan_ = {}; moving_ = false; activeVehicle_ = activeRoot_ = 0; status_ = -20; return status_; }
    */
    Overlay::Vector3 position{};
    if (!read(*memory_, root + Offsets::SceneComponentWorldLocation, position) || !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) { status_ = -17; return status_; }
    if (activeVehicle_ != vehicle || activeRoot_ != root || directional_ != input.directionalFlight) { plan_ = {}; activeVehicle_ = vehicle; activeRoot_ = root; directional_ = input.directionalFlight; moving_ = false; }
    const auto stopVelocity = [&]() {
        if (!moving_) return;
        const auto response = Call::bridge::Execute(root, "PrimitiveComponent", "SetPhysicsLinearVelocity", velocityParameters({}), vehicle + Offsets::ActorRootComponent, 500);
        moving_ = !response.success;
    };
    const auto speed = static_cast<std::uint32_t>(std::clamp(std::lround(input.speedMetersPerSecond * 100.0), 100L, 15000L));
    Overlay::Vector3 velocity{};
    if (input.directionalFlight) {
        if (input.axes.forward || input.axes.right || input.axes.vertical) {
            Overlay::Rotator rotation{};
            if (!read(*memory_, input.controller + Offsets::ControllerControlRotation, rotation) || !std::isfinite(rotation.yaw)) { stopVelocity(); plan_ = {}; status_ = -7; return status_; }
            const auto direction = cameraRelativeFlightDirection(input.axes, rotation.yaw);
            if (!direction) { stopVelocity(); plan_ = {}; status_ = -7; return status_; }
            if (!Ps4::Shell::planVehicleFly(plan_, *direction, speed, micros(now), velocity)) { stopVelocity(); plan_ = {}; status_ = -7; return status_; }
        } else {
            plan_ = {};
        }
    } else {
        const auto chest = selectChest(input, position, plan_.chest, now < skipUntil_ ? skippedChest_ : 0);
        if (!chest) {
            stopVelocity();
            status_ = -6;
            plan_ = {};
            return status_;
        }
        if (!Ps4::Shell::planCannonFlight(plan_, chest->actor, position, {chest->x, chest->y, chest->z}, speed, micros(now), velocity)) { status_ = -17; return status_; }
        if (micros(now) - plan_.lastProgressMicroseconds > 5000000) {
            stopVelocity();
            skippedChest_ = chest->actor;
            skipUntil_ = now + std::chrono::seconds(20);
            plan_ = {};
            status_ = -18;
            return status_;
        }
    }
    const auto response = Call::bridge::Execute(root, "PrimitiveComponent", "SetPhysicsLinearVelocity", velocityParameters(velocity), vehicle + Offsets::ActorRootComponent, 500);
    if (response.success) moving_ = true;
    status_ = response.success ? 1 : -7;
    if (!response.success && now >= nextErrorLog_) { std::cerr << "linux vehicle flight: " << response.error << '\n'; nextErrorLog_ = now + std::chrono::seconds(2); }
    return status_;
}

}
