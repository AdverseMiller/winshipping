#include "platform/ps4/CameraProbe.hpp"

#include "Offsets.hpp"
#include "math/Finite.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace Winshipping::Ps4 {
namespace {

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};
static_assert(sizeof(RemoteArray) == 16);
static_assert(sizeof(Overlay::Vector3) == 0x18);
static_assert(sizeof(Overlay::Rotator) == 0x18);
constexpr std::size_t ControllerFieldSpanBytes = Offsets::PlayerControllerCameraManager - Offsets::PlayerControllerAcknowledgedPawn + sizeof(std::uint64_t);
static_assert(Offsets::PlayerControllerCameraManager > Offsets::PlayerControllerAcknowledgedPawn && ControllerFieldSpanBytes <= 64);

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

std::optional<std::uint64_t> pointerAt(ProcessMemory& memory, std::uint64_t address) {
    std::uint64_t pointer{};
    if (memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&pointer), sizeof(pointer)}) != 0 || !validPointer(pointer)) return std::nullopt;
    return pointer;
}

bool validCamera(const Overlay::CameraView& view) {
    const auto& location = view.location;
    const auto& rotation = view.rotation;
    if (!Math::isFinite(location.x) || !Math::isFinite(location.y) || !Math::isFinite(location.z)) return false;
    if (std::max({__builtin_fabs(location.x), __builtin_fabs(location.y), __builtin_fabs(location.z)}) > 1e8) return false;
    if (!Math::isFinite(rotation.pitch) || !Math::isFinite(rotation.yaw) || !Math::isFinite(rotation.roll)) return false;
    if (__builtin_fabs(rotation.pitch) > 180.0 || __builtin_fabs(rotation.yaw) > 3600.0 || __builtin_fabs(rotation.roll) > 3600.0) return false;
    return Math::isFinite(view.fov) && view.fov >= 20.0 && view.fov <= 170.0;
}

}

std::optional<CameraSnapshot> probeCamera(ProcessMemory& memory, const WorldProbe& world, std::string& error) {
    const auto gameInstance = pointerAt(memory, world.world + Offsets::WorldOwningGameInstance);
    if (!gameInstance) { error = "PS4 OwningGameInstance is unavailable"; return std::nullopt; }
    RemoteArray localPlayers{};
    if (memory.read(*gameInstance + Offsets::GameInstanceLocalPlayers, MutableBytes{reinterpret_cast<std::uint8_t*>(&localPlayers), sizeof(localPlayers)}) != 0 || localPlayers.count < 1 || localPlayers.count > 4 || localPlayers.capacity < localPlayers.count || localPlayers.capacity > 16 || !validPointer(localPlayers.data)) { error = "PS4 LocalPlayers has invalid bounds"; return std::nullopt; }
    const auto localPlayer = pointerAt(memory, localPlayers.data);
    const auto controller = localPlayer ? pointerAt(memory, *localPlayer + Offsets::LocalPlayerPlayerController) : std::nullopt;
    const auto manager = controller ? pointerAt(memory, *controller + Offsets::PlayerControllerCameraManager) : std::nullopt;
    if (!localPlayer || !controller || !manager) { error = "PS4 local camera pointer chain is incomplete"; return std::nullopt; }
    std::array<std::uint8_t, 0x34> pov{};
    if (memory.read(*manager + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov, MutableBytes{pov}) != 0) { error = "PS4 CameraCache POV is unreadable"; return std::nullopt; }
    CameraSnapshot snapshot{};
    std::memcpy(&snapshot.view.location, pov.data() + Offsets::MinimalViewLocation, sizeof(snapshot.view.location));
    std::memcpy(&snapshot.view.rotation, pov.data() + Offsets::MinimalViewRotation, sizeof(snapshot.view.rotation));
    float fov{};
    std::memcpy(&fov, pov.data() + Offsets::MinimalViewFov, sizeof(fov));
    snapshot.view.fov = fov;
    snapshot.localController = *controller;
    std::uint64_t localPawn{};
    std::uint64_t confirmedManager{};
    std::array<std::uint8_t, ControllerFieldSpanBytes> controllerFields{};
    if (memory.read(*controller + Offsets::PlayerControllerAcknowledgedPawn, MutableBytes{controllerFields}) == 0) {
        std::memcpy(&localPawn, controllerFields.data(), sizeof(localPawn));
        std::memcpy(&confirmedManager, controllerFields.data() + Offsets::PlayerControllerCameraManager - Offsets::PlayerControllerAcknowledgedPawn, sizeof(confirmedManager));
    } else {
        if (memory.read(*controller + Offsets::PlayerControllerAcknowledgedPawn, MutableBytes{reinterpret_cast<std::uint8_t*>(&localPawn), sizeof(localPawn)}) != 0) { error = "PS4 local pawn pointer is unreadable"; return std::nullopt; }
        if (memory.read(*controller + Offsets::PlayerControllerCameraManager, MutableBytes{reinterpret_cast<std::uint8_t*>(&confirmedManager), sizeof(confirmedManager)}) != 0) { error = "PS4 camera changed or contains invalid values"; return std::nullopt; }
    }
    snapshot.localPawn = validPointer(localPawn) ? localPawn : 0;
    if (!validPointer(confirmedManager) || confirmedManager != *manager || !validCamera(snapshot.view)) { error = "PS4 camera changed or contains invalid values"; return std::nullopt; }
    return snapshot;
}

}
