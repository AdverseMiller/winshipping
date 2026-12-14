#include "Offsets.hpp"
#include "overlay/Projection.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/PlayerPreview.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <optional>
#include <string>
#include <unordered_map>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    std::size_t reads{};
    std::size_t combinedControllerReads{};
    std::size_t combinedPawnReads{};
    std::uint64_t mutateAfterRead{};
    std::uint64_t mutateAddress{};
    std::uint64_t mutateValue{};

    int read(std::uint64_t address, MutableBytes output) override {
        ++reads;
        if (output.size() == Offsets::PlayerControllerCameraManager - Offsets::PlayerControllerAcknowledgedPawn + sizeof(std::uint64_t) && address == controllerFieldAddress_) ++combinedControllerReads;
        if (output.size() == Offsets::CharacterCapsuleComponent - Offsets::ActorRootComponent + sizeof(std::uint64_t) && address == pawnFieldAddress_) ++combinedPawnReads;
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto byte = bytes_.find(address + index);
            if (byte == bytes_.end()) return -1;
            output.data()[index] = byte->second;
        }
        if (address == mutateAfterRead) { put(mutateAddress, mutateValue); mutateAfterRead = 0; }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes_[address + index] = source[index];
    }

    void fill(std::uint64_t address, std::size_t length) {
        for (std::size_t index = 0; index < length; ++index) bytes_[address + index] = 0;
    }

    void erase(std::uint64_t address, std::size_t length) {
        for (std::size_t index = 0; index < length; ++index) bytes_.erase(address + index);
    }

    void setControllerFieldAddress(std::uint64_t address) { controllerFieldAddress_ = address; }
    void setPawnFieldAddress(std::uint64_t address) { pawnFieldAddress_ = address; }

  private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
    std::uint64_t controllerFieldAddress_{};
    std::uint64_t pawnFieldAddress_{};
};

struct RemoteArray {
    std::uint64_t data;
    std::int32_t count;
    std::int32_t capacity;
};

}

int main() {
    using Winshipping::Overlay::CameraView;
    using Winshipping::Overlay::Rotator;
    using Winshipping::Overlay::Vector3;
    const CameraView forward{Vector3{0, 0, 0}, Rotator{0, 0, 0}, 90};
    const auto centered = Winshipping::Overlay::worldToScreen(Vector3{1000, 0, 0}, forward, 1920, 1080);
    const auto right = Winshipping::Overlay::worldToScreen(Vector3{1000, 100, 0}, forward, 1920, 1080);
    assert(centered && centered->first == 960 && centered->second == 540 && right && right->first > centered->first);
    std::optional<double> behindDepth;
    assert(!Winshipping::Overlay::worldToScreen(Vector3{-1000, 0, 0}, forward, 1920, 1080, &behindDepth) && behindDepth && *behindDepth < 0);
    const CameraView turned{Vector3{0, 0, 0}, Rotator{0, 90, 0}, 90};
    const auto turnedCenter = Winshipping::Overlay::worldToScreen(Vector3{0, 1000, 0}, turned, 1920, 1080);
    const auto turnedRight = Winshipping::Overlay::worldToScreen(Vector3{-100, 1000, 0}, turned, 1920, 1080);
    assert(turnedCenter && std::abs(turnedCenter->first - 960.0) < 0.001 && turnedRight && turnedRight->first > turnedCenter->first);

    constexpr std::uint64_t worldAddress = 0x10010000;
    constexpr std::uint64_t instance = 0x10020000;
    constexpr std::uint64_t localPlayers = 0x10030000;
    constexpr std::uint64_t localPlayer = 0x10040000;
    constexpr std::uint64_t controller = 0x10050000;
    constexpr std::uint64_t manager = 0x10060000;
    constexpr std::uint64_t state = 0x10070000;
    constexpr std::uint64_t pawn = 0x10080000;
    constexpr std::uint64_t root = 0x10090000;
    const Winshipping::Ps4::WorldProbe world{0x10001000, 0x10002000, worldAddress, 0x10003000, 1};
    FixtureMemory memory;
    memory.put(worldAddress + Offsets::WorldOwningGameInstance, instance);
    memory.put(instance + Offsets::GameInstanceLocalPlayers, RemoteArray{localPlayers, 1, 1});
    memory.put(localPlayers, localPlayer);
    memory.put(localPlayer + Offsets::LocalPlayerPlayerController, controller);
    memory.setControllerFieldAddress(controller + Offsets::PlayerControllerAcknowledgedPawn);
    memory.fill(controller + Offsets::PlayerControllerAcknowledgedPawn, Offsets::PlayerControllerCameraManager - Offsets::PlayerControllerAcknowledgedPawn + sizeof(std::uint64_t));
    memory.put(controller + Offsets::PlayerControllerCameraManager, manager);
    memory.put(controller + Offsets::PlayerControllerAcknowledgedPawn, std::uint64_t{0});
    const std::uint64_t pov = manager + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov;
    memory.fill(pov, 0x34);
    memory.put(pov + Offsets::MinimalViewLocation, Vector3{0, 0, 0});
    memory.put(pov + Offsets::MinimalViewRotation, Rotator{0, 0, 0});
    memory.put(pov + Offsets::MinimalViewFov, 90.0f);
    std::string error;
    const auto camera = Winshipping::Ps4::probeCamera(memory, world, error);
    assert(camera && camera->view.fov == 90 && camera->localController == controller && camera->localPawn == 0);
    assert(memory.reads == 7 && memory.combinedControllerReads == 1);
    memory.erase(controller + Offsets::PlayerControllerAcknowledgedPawn + sizeof(std::uint64_t), Offsets::PlayerControllerCameraManager - Offsets::PlayerControllerAcknowledgedPawn - sizeof(std::uint64_t));
    const auto fallbackReadsBefore = memory.reads;
    const auto fallback = Winshipping::Ps4::probeCamera(memory, world, error);
    assert(fallback && fallback->view.fov == 90 && memory.reads - fallbackReadsBefore == 9);
    memory.fill(controller + Offsets::PlayerControllerAcknowledgedPawn + sizeof(std::uint64_t), Offsets::PlayerControllerCameraManager - Offsets::PlayerControllerAcknowledgedPawn - sizeof(std::uint64_t));
    memory.mutateAfterRead = pov;
    memory.mutateAddress = controller + Offsets::PlayerControllerCameraManager;
    memory.mutateValue = 0x100B0000;
    error.clear();
    assert(!Winshipping::Ps4::probeCamera(memory, world, error) && error.find("changed") != std::string::npos);
    memory.put(controller + Offsets::PlayerControllerCameraManager, manager);

    Winshipping::Ps4::PlayerProbeResult players;
    players.players.push_back(Winshipping::Ps4::PlayerProbeEntry{state, pawn, root, 0x100A0000, 2, Offsets::PlayerPawnDbnoMask, Winshipping::Ps4::RelativePosition{1000, 0, 0}});
    memory.put(state + Offsets::PlayerStatePawnPrivate, pawn);
    memory.setPawnFieldAddress(pawn + Offsets::ActorRootComponent);
    memory.fill(pawn + Offsets::ActorRootComponent, Offsets::CharacterCapsuleComponent - Offsets::ActorRootComponent + sizeof(std::uint64_t));
    memory.put(pawn + Offsets::ActorRootComponent, root);
    memory.put(pawn + Offsets::CharacterCapsuleComponent, root);
    memory.fill(root + Offsets::SceneComponentAttachParent, 0xB8);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Vector3{1000, 0, 0});
    memory.put(root + Offsets::SceneComponentRelativeScale, Vector3{1, 1, 1});
    memory.put(root + Offsets::CapsuleHalfHeight, 75.0f);
    memory.put(root + Offsets::CapsuleRadius, 32.0f);
    const OverlayViewport viewport{1920, 1080};
    const auto previewReadsBefore = memory.reads;
    const auto preview = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(memory.reads - previewReadsBefore == 6 && memory.combinedPawnReads == 1);
    assert(preview.boxes.size() == 1 && preview.boxes[0].box.actor == pawn && preview.boxes[0].box.downed && preview.boxes[0].team == 2);
    assert(preview.boxes[0].box.x < 960 && preview.boxes[0].box.x + preview.boxes[0].box.width > 960 && preview.boxes[0].box.y < 540 && preview.boxes[0].box.y + preview.boxes[0].box.height > 540);
    assert(preview.boxes[0].capsuleHalfHeight == 75.0 && preview.boxes[0].capsuleRadius == 32.0 && !preview.boxes[0].box.visible);
    memory.erase(pawn + Offsets::ActorRootComponent + sizeof(std::uint64_t), Offsets::CharacterCapsuleComponent - Offsets::ActorRootComponent - sizeof(std::uint64_t));
    const auto fallbackPreviewReadsBefore = memory.reads;
    const auto fallbackPreview = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(fallbackPreview.boxes.size() == 1 && memory.reads - fallbackPreviewReadsBefore == 8);
    memory.fill(pawn + Offsets::ActorRootComponent + sizeof(std::uint64_t), Offsets::CharacterCapsuleComponent - Offsets::ActorRootComponent - sizeof(std::uint64_t));
    auto invalidCamera = *camera;
    volatile std::uint64_t nonfiniteBits = 0x7ff8000000000001ULL;
    const std::uint64_t fovBits = nonfiniteBits;
    std::memcpy(&invalidCamera.view.fov, &fovBits, sizeof(fovBits));
    const auto invalidFov = Winshipping::Ps4::projectPlayerPreview(memory, players, invalidCamera, viewport);
    assert(invalidFov.boxes.empty() && invalidFov.projectionRejected == 1);
    invalidCamera = *camera;
    std::memcpy(&invalidCamera.view.rotation.yaw, &fovBits, sizeof(fovBits));
    const auto invalidRotation = Winshipping::Ps4::projectPlayerPreview(memory, players, invalidCamera, viewport);
    assert(invalidRotation.boxes.empty() && invalidRotation.projectionRejected == 1);

    auto localCamera = *camera;
    localCamera.localPawn = pawn;
    const auto local = Winshipping::Ps4::projectPlayerPreview(memory, players, localCamera, viewport);
    assert(local.boxes.empty() && local.localSkipped == 1);
    memory.put(state + Offsets::PlayerStatePawnPrivate, std::uint64_t{0});
    const auto stale = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(stale.boxes.empty() && stale.staleSkipped == 1);
    memory.put(state + Offsets::PlayerStatePawnPrivate, pawn);
    memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0x100B0000});
    const auto attached = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(attached.boxes.empty() && attached.attachedSkipped == 1);
    memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    memory.put(root + Offsets::CapsuleRadius, 250.0f);
    const auto invalidCapsule = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(invalidCapsule.boxes.empty() && invalidCapsule.capsuleRejected == 1);
    memory.put(root + Offsets::CapsuleRadius, 32.0f);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Vector3{10, 0, 0});
    const auto cameraInside = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(cameraInside.boxes.empty() && cameraInside.projectionRejected == 1);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Vector3{40, 0, 0});
    const auto allEdges = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(allEdges.boxes.empty() && allEdges.projectionRejected == 1);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Vector3{10, 40, 75});
    const auto partialNearClip = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(partialNearClip.boxes.size() == 1 && partialNearClip.projectionRejected == 0);
    assert(partialNearClip.boxes[0].box.x > 960 && partialNearClip.boxes[0].box.y == 0);
    assert(partialNearClip.boxes[0].box.x + partialNearClip.boxes[0].box.width == viewport.width && partialNearClip.boxes[0].box.height < viewport.height);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Vector3{-1000, 0, 0});
    const auto behind = Winshipping::Ps4::projectPlayerPreview(memory, players, *camera, viewport);
    assert(behind.boxes.empty() && behind.projectionRejected == 1);
    memory.put(pov + Offsets::MinimalViewFov, 0.0f);
    error.clear();
    assert(!Winshipping::Ps4::probeCamera(memory, world, error) && error.find("invalid") != std::string::npos);
    std::cout << "PS4 player preview tests passed\n";
}
