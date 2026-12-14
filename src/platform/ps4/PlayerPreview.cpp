#include "platform/ps4/PlayerPreview.hpp"

#include "Offsets.hpp"
#include "math/Finite.hpp"
#include "overlay/Projection.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace Winshipping::Ps4 {
namespace {

constexpr std::size_t PawnRootCapsuleBytes = Offsets::CharacterCapsuleComponent - Offsets::ActorRootComponent + sizeof(std::uint64_t);
static_assert(Offsets::CharacterCapsuleComponent > Offsets::ActorRootComponent && PawnRootCapsuleBytes <= 512);

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

bool readPointer(ProcessMemory& memory, std::uint64_t address, std::uint64_t& pointer) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&pointer), sizeof(pointer)}) == 0; }

bool readPawnComponents(ProcessMemory& memory, std::uint64_t pawn, std::uint64_t& root, std::uint64_t& capsule) {
    std::array<std::uint8_t, PawnRootCapsuleBytes> fields{};
    if (memory.read(pawn + Offsets::ActorRootComponent, MutableBytes{fields}) == 0) {
        std::memcpy(&root, fields.data(), sizeof(root));
        std::memcpy(&capsule, fields.data() + Offsets::CharacterCapsuleComponent - Offsets::ActorRootComponent, sizeof(capsule));
        return true;
    }
    return readPointer(memory, pawn + Offsets::ActorRootComponent, root) && readPointer(memory, pawn + Offsets::CharacterCapsuleComponent, capsule);
}

bool validLocation(const Overlay::Vector3& point) { return Math::isFinite(point.x) && Math::isFinite(point.y) && Math::isFinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }

struct CameraProjection {
    Overlay::Vector3 forward{};
    Overlay::Vector3 rightAxis{};
    Overlay::Vector3 upAxis{};
    double focal{};
};

bool buildCameraProjection(const Overlay::CameraView& camera, OverlayViewport viewport, CameraProjection& projection) {
    if (!Math::isFinite(camera.fov) || camera.fov < 20.0 || camera.fov > 170.0) return false;
    constexpr double degreesToRadians = 0.017453292519943295769;
    const double pitch = camera.rotation.pitch * degreesToRadians;
    const double yaw = camera.rotation.yaw * degreesToRadians;
    const double sinPitch = std::sin(pitch);
    const double cosPitch = std::cos(pitch);
    const double sinYaw = std::sin(yaw);
    const double cosYaw = std::cos(yaw);
    projection.forward = {cosPitch * cosYaw, cosPitch * sinYaw, sinPitch};
    projection.rightAxis = {-sinYaw, cosYaw, 0.0};
    projection.upAxis = {-sinPitch * cosYaw, -sinPitch * sinYaw, cosPitch};
    projection.focal = static_cast<double>(viewport.width) * 0.5 / std::tan(camera.fov * degreesToRadians * 0.5);
    return Math::isFinite(projection.focal) && projection.focal > 0.0;
}

bool validCapsule(float halfHeight, float radius, const Overlay::Vector3& scale) {
    if (!Math::isFinite(halfHeight) || !Math::isFinite(radius) || halfHeight < 20.0f || halfHeight > 200.0f || radius < 10.0f || radius > 100.0f || radius > halfHeight) return false;
    if (!Math::isFinite(scale.x) || !Math::isFinite(scale.y) || !Math::isFinite(scale.z) || scale.x < 0.1 || scale.x > 10.0 || scale.y < 0.1 || scale.y > 10.0 || scale.z < 0.1 || scale.z > 10.0) return false;
    return __builtin_fabs(scale.x - scale.y) <= 0.05 && __builtin_fabs(scale.x - scale.z) <= 0.05;
}

bool includeProjected(const Overlay::CameraRelativePoint& point, double focal, OverlayViewport viewport, double& left, double& top, double& right, double& bottom) {
    if (!Math::isFinite(point.horizontal) || !Math::isFinite(point.vertical) || !Math::isFinite(point.depth) || point.depth <= 0.0) return false;
    const double x = static_cast<double>(viewport.width) * 0.5 + point.horizontal * focal / point.depth;
    const double y = static_cast<double>(viewport.height) * 0.5 - point.vertical * focal / point.depth;
    if (!Math::isFinite(x) || !Math::isFinite(y)) return false;
    left = std::min(left, x);
    top = std::min(top, y);
    right = std::max(right, x);
    bottom = std::max(bottom, y);
    return true;
}

bool capsuleBounds(const Overlay::Vector3& location, double halfHeight, double radius, const Overlay::CameraView& camera, const CameraProjection& projection, OverlayViewport viewport, double& left, double& top, double& right, double& bottom) {
    constexpr double nearDepth = 1.001;
    const Overlay::Vector3 delta{location.x - camera.location.x, location.y - camera.location.y, location.z - camera.location.z};
    std::array<Overlay::CameraRelativePoint, 8> corners{};
    for (std::size_t index = 0; index < corners.size(); ++index) {
        const double x = delta.x + ((index & 1u) ? radius : -radius);
        const double y = delta.y + ((index & 2u) ? radius : -radius);
        const double z = delta.z + ((index & 4u) ? halfHeight : -halfHeight);
        corners[index] = {x * projection.rightAxis.x + y * projection.rightAxis.y + z * projection.rightAxis.z, x * projection.upAxis.x + y * projection.upAxis.y + z * projection.upAxis.z, x * projection.forward.x + y * projection.forward.y + z * projection.forward.z};
        if (!Math::isFinite(corners[index].horizontal) || !Math::isFinite(corners[index].vertical) || !Math::isFinite(corners[index].depth)) return false;
    }
    left = 1e100;
    top = 1e100;
    right = -1e100;
    bottom = -1e100;
    std::size_t projected{};
    for (const auto& corner : corners) {
        if (corner.depth < nearDepth) continue;
        if (!includeProjected(corner, projection.focal, viewport, left, top, right, bottom)) return false;
        ++projected;
    }
    for (std::size_t index = 0; index < corners.size(); ++index) {
        for (unsigned axis = 0; axis < 3u; ++axis) {
            const std::size_t bit = static_cast<std::size_t>(1u) << axis;
            if (index & bit) continue;
            const auto& first = corners[index];
            const auto& second = corners[index | bit];
            if ((first.depth >= nearDepth) == (second.depth >= nearDepth)) continue;
            const double fraction = (nearDepth - first.depth) / (second.depth - first.depth);
            const Overlay::CameraRelativePoint clipped{first.horizontal + (second.horizontal - first.horizontal) * fraction, first.vertical + (second.vertical - first.vertical) * fraction, nearDepth};
            if (!includeProjected(clipped, projection.focal, viewport, left, top, right, bottom)) return false;
            ++projected;
        }
    }
    if (!projected || !Math::isFinite(left) || !Math::isFinite(top) || !Math::isFinite(right) || !Math::isFinite(bottom)) return false;
    // A box spanning the entire view cannot meaningfully track a pawn; near-plane clipping can inflate its corners this far.
    if (left <= 0.0 && right >= viewport.width && top <= 0.0 && bottom >= viewport.height) return false;
    return right - left >= 2.0 && bottom - top >= 4.0;
}

}

PlayerPreviewResult projectPlayerPreview(ProcessMemory& memory, const PlayerProbeResult& players, const CameraSnapshot& camera, OverlayViewport viewport) {
    PlayerPreviewResult result;
    if (!viewport) return result;
    CameraProjection projection{};
    const bool projectionReady = buildCameraProjection(camera.view, viewport, projection);
    for (const PlayerProbeEntry& player : players.players) {
        if (!validPointer(player.pawn) || !validPointer(player.root) || !player.relativePosition) continue;
        if (camera.localPawn && player.pawn == camera.localPawn) { ++result.localSkipped; continue; }
        std::uint64_t confirmedPawn{};
        std::uint64_t confirmedRoot{};
        std::uint64_t capsule{};
        if (!readPointer(memory, player.playerState + Offsets::PlayerStatePawnPrivate, confirmedPawn) || confirmedPawn != player.pawn || !readPawnComponents(memory, player.pawn, confirmedRoot, capsule) || confirmedRoot != player.root || !validPointer(capsule)) { ++result.staleSkipped; continue; }
        if (capsule != player.root) { ++result.capsuleRejected; continue; }
        std::array<std::uint8_t, 0xB8> rootFields{};
        std::array<std::uint8_t, 8> dimensions{};
        std::array<ReadRequest, 2> fields{{{player.root + Offsets::SceneComponentAttachParent, MutableBytes{rootFields}}, {capsule + Offsets::CapsuleHalfHeight, MutableBytes{dimensions}}}};
        if (memory.readBatch(MutableReadRequests{fields}) != 0) { ++result.staleSkipped; continue; }
        std::uint64_t attachParent{};
        Overlay::Vector3 location{};
        Overlay::Vector3 scale{};
        float halfHeight{};
        float radius{};
        std::memcpy(&attachParent, rootFields.data(), sizeof(attachParent));
        std::memcpy(&location, rootFields.data() + Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent, sizeof(location));
        std::memcpy(&scale, rootFields.data() + Offsets::SceneComponentRelativeScale - Offsets::SceneComponentAttachParent, sizeof(scale));
        std::memcpy(&halfHeight, dimensions.data(), sizeof(halfHeight));
        std::memcpy(&radius, dimensions.data() + sizeof(halfHeight), sizeof(radius));
        if (attachParent) { ++result.attachedSkipped; continue; }
        if (!validLocation(location) || !validCapsule(halfHeight, radius, scale)) { ++result.capsuleRejected; continue; }
        if (!readPointer(memory, player.playerState + Offsets::PlayerStatePawnPrivate, confirmedPawn) || confirmedPawn != player.pawn || !readPointer(memory, player.pawn + Offsets::ActorRootComponent, confirmedRoot) || confirmedRoot != player.root) { ++result.staleSkipped; continue; }
        const double scaledHalfHeight = static_cast<double>(halfHeight) * scale.x;
        const double scaledRadius = static_cast<double>(radius) * scale.x;
        double left{}, top{}, right{}, bottom{};
        if (!projectionReady || !capsuleBounds(location, scaledHalfHeight, scaledRadius, camera.view, projection, viewport, left, top, right, bottom)) { ++result.projectionRejected; continue; }
        if (right <= 0.0 || bottom <= 0.0 || left >= viewport.width || top >= viewport.height) { ++result.offscreenSkipped; continue; }
        const double clippedLeft = std::clamp(left, 0.0, static_cast<double>(viewport.width - 1));
        const double clippedTop = std::clamp(top, 0.0, static_cast<double>(viewport.height - 1));
        const double clippedRight = std::clamp(right, clippedLeft + 1.0, static_cast<double>(viewport.width));
        const double clippedBottom = std::clamp(bottom, clippedTop + 1.0, static_cast<double>(viewport.height));
        const Unreal::PlayerBox box{player.pawn, static_cast<std::uint16_t>(std::lround(clippedLeft)), static_cast<std::uint16_t>(std::lround(clippedTop)), static_cast<std::uint16_t>(std::max(1.0, std::round(clippedRight - clippedLeft))), static_cast<std::uint16_t>(std::max(1.0, std::round(clippedBottom - clippedTop))), false, (player.dbnoFlags & Offsets::PlayerPawnDbnoMask) != 0};
        const double dx = location.x - camera.view.location.x;
        const double dy = location.y - camera.view.location.y;
        const double dz = location.z - camera.view.location.z;
        result.boxes.push_back(PreviewBox{box, player.team, std::sqrt(dx * dx + dy * dy + dz * dz), scaledHalfHeight, scaledRadius});
    }
    return result;
}

}
