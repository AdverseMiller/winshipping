#include "platform/ps4/display/shell/runtime/CameraSnap.hpp"

#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace Winshipping::Ps4::Shell {
namespace {

constexpr double RadiansToDegrees = 57.295779513082320876;
constexpr double DegreesToRadians = 0.017453292519943295769;
static_assert(sizeof(Overlay::Rotator) == 0x18);

bool finite(const Overlay::Vector3& point) { return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }
bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }

}

std::optional<Overlay::Rotator> controlRotationToward(const Overlay::Vector3& camera, const Overlay::Vector3& target) {
    if (!finite(camera) || !finite(target)) return std::nullopt;
    const double x = target.x - camera.x;
    const double y = target.y - camera.y;
    const double z = target.z - camera.z;
    const double horizontal = std::hypot(x, y);
    const double distance = std::hypot(horizontal, z);
    if (!std::isfinite(distance) || distance < 25.0 || distance > 5000.0 || horizontal < 10.0) return std::nullopt;
    const double pitch = std::atan2(z, horizontal) * RadiansToDegrees;
    if (!std::isfinite(pitch) || __builtin_fabs(pitch) > 80.0) return std::nullopt;
    return Overlay::Rotator{pitch, std::atan2(y, x) * RadiansToDegrees, 0.0};
}

bool cameraFacesTarget(const Overlay::CameraView& camera, const Overlay::Vector3& target, double maximumErrorDegrees) {
    if (!finite(camera.location) || !finite(target) || !std::isfinite(camera.rotation.pitch) || !std::isfinite(camera.rotation.yaw) || !std::isfinite(maximumErrorDegrees) || maximumErrorDegrees <= 0.0 || maximumErrorDegrees > 45.0) return false;
    const auto expected = controlRotationToward(camera.location, target);
    if (!expected) return false;
    const double pitch = camera.rotation.pitch * DegreesToRadians;
    const double yaw = camera.rotation.yaw * DegreesToRadians;
    const double aimPitch = expected->pitch * DegreesToRadians;
    const double aimYaw = expected->yaw * DegreesToRadians;
    const double dot = std::clamp(std::cos(pitch) * std::cos(aimPitch) * std::cos(yaw - aimYaw) + std::sin(pitch) * std::sin(aimPitch), -1.0, 1.0);
    return std::acos(dot) * RadiansToDegrees <= maximumErrorDegrees;
}

void CameraSnap::reset() { phase_ = Phase::Start; target_ = {}; deadline_ = {}; }

CameraSnap::Result CameraSnap::tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, std::uint64_t controller, std::uint64_t pawn, const Overlay::Vector3& target, std::chrono::steady_clock::time_point now) {
    if (phase_ == Phase::Ready) return Result::Ready;
    if (phase_ == Phase::Failed || !pointer(controller) || !pointer(pawn) || !finite(target)) return Result::Failed;
    std::string error;
    if (phase_ == Phase::Start) {
        const auto camera = probeCamera(memory, world, error);
        if (!camera || camera->localController != controller || camera->localPawn != pawn) { phase_ = Phase::Failed; return Result::Failed; }
        const auto rotation = controlRotationToward(camera->view.location, target);
        std::uint64_t controllerClass{};
        if (!rotation || memory.read(controller + Offsets::ObjectClass, MutableBytes{reinterpret_cast<std::uint8_t*>(&controllerClass), sizeof(controllerClass)}) != 0 || !pointer(controllerClass)) { phase_ = Phase::Failed; return Result::Failed; }
        Agent::ReflectedCall call{};
        call.imageBase = imageBase;
        call.world = world.world;
        call.controller = controller;
        call.pawn = pawn;
        call.target = controller;
        call.guardObject = controller;
        call.guardClass = controllerClass;
        call.functionIndex = 0x76d;
        call.parameterSize = sizeof(*rotation);
        std::memcpy(call.owner, "Controller", sizeof("Controller"));
        std::memcpy(call.function, "SetControlRotation", sizeof("SetControlRotation"));
        std::memcpy(call.parameters, &*rotation, sizeof(*rotation));
        const int submitted = shell_agent_submit_reflected(&call, sizeof(call));
        if (submitted == 0) return Result::Pending;
        if (submitted != 1) { phase_ = Phase::Failed; return Result::Failed; }
        target_ = target;
        deadline_ = now + std::chrono::seconds(2);
        phase_ = Phase::AwaitCall;
        return Result::Pending;
    }
    if (phase_ == Phase::AwaitCall) {
        Agent::ReflectedCall output{};
        int status{};
        const int received = shell_agent_take_reflected_result(&output, sizeof(output), &status);
        if (received == 0 && now < deadline_) return Result::Pending;
        if (received != 1 || status != static_cast<int>(Agent::CallStatus::Ok)) { phase_ = Phase::Failed; return Result::Failed; }
        phase_ = Phase::AwaitView;
        deadline_ = now + std::chrono::seconds(1);
    }
    const auto camera = probeCamera(memory, world, error);
    if (!camera || camera->localController != controller || camera->localPawn != pawn) { phase_ = Phase::Failed; return Result::Failed; }
    if (cameraFacesTarget(camera->view, target_, 4.0)) { phase_ = Phase::Ready; return Result::Ready; }
    if (now >= deadline_) { phase_ = Phase::Failed; return Result::Failed; }
    return Result::Pending;
}

}
