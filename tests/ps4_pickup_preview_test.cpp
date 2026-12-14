#include "Offsets.hpp"
#include "platform/ps4/PickupPreview.hpp"

#include <cassert>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <unordered_map>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    std::size_t reads{};

    int read(std::uint64_t address, MutableBytes output) override {
        ++reads;
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto byte = bytes_.find(address + index);
            if (byte == bytes_.end()) return -1;
            output.data()[index] = byte->second;
        }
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

  private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
};

}

int main() {
    constexpr std::uint64_t actor = 0x10000000;
    constexpr std::uint64_t root = 0x10010000;
    constexpr std::uint64_t definition = 0x10020000;
    FixtureMemory memory;
    memory.fill(actor + Offsets::ActorRootComponent, Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition - Offsets::ActorRootComponent + sizeof(std::uint64_t));
    memory.fill(root + Offsets::SceneComponentAttachParent, Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent + sizeof(Winshipping::Overlay::Vector3));
    memory.put(actor + Offsets::ActorRootComponent, root);
    memory.put(actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, definition);
    memory.put(actor + Offsets::PickupFlags, std::uint8_t{0});
    memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    memory.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0, 0.0, 0.0});
    Winshipping::Ps4::PickupProbeResult pickups;
    pickups.pickups.push_back({actor, root, definition, "Shield Potion", Unreal::ItemRarity::Rare, Winshipping::Overlay::Vector3{1000.0, 0.0, 0.0}, true, true});
    Winshipping::Ps4::CameraSnapshot camera{{{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, 90.0}, 0, 0};
    const auto preview = Winshipping::Ps4::projectPickupPreview(memory, pickups, camera, OverlayViewport{1280, 720});
    assert(memory.reads == 2);
    assert(preview.markers.size() == 1 && preview.markers[0].name == "Shield Potion" && preview.markers[0].rarity == Unreal::ItemRarity::Rare);
    assert(preview.markers[0].x == 640 && preview.markers[0].y == 360 && preview.markers[0].distanceMeters == 10.0);
    assert(preview.weaponActors.count(actor) == 1);
    FixtureMemory sparse;
    sparse.put(actor + Offsets::ActorRootComponent, root);
    sparse.put(actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, definition);
    sparse.put(actor + Offsets::PickupFlags, std::uint8_t{0});
    sparse.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    sparse.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0, 0.0, 0.0});
    const auto fallback = Winshipping::Ps4::projectPickupPreview(sparse, pickups, camera, OverlayViewport{1280, 720});
    assert(fallback.markers.size() == 1 && fallback.markers[0].x == preview.markers[0].x && sparse.reads == 7);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0, 2500.0, 0.0});
    const auto hidden = Winshipping::Ps4::projectPickupPreview(memory, pickups, camera, OverlayViewport{1280, 720});
    assert(hidden.markers.empty() && hidden.offscreenSkipped == 1);
    const auto traced = Winshipping::Ps4::projectPickupPreview(memory, pickups, camera, OverlayViewport{1280, 720}, {"shield"}, true);
    assert(traced.markers.size() == 1 && traced.markers[0].keywordMatched && traced.markers[0].offscreen && traced.markers[0].x > 640);
    assert(traced.weaponActors.count(actor) == 1);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0, -980.0, 0.0});
    const auto edgeClipped = Winshipping::Ps4::projectPickupPreview(memory, pickups, camera, OverlayViewport{1280, 720}, {"shield"}, true);
    assert(edgeClipped.markers.size() == 1 && edgeClipped.markers[0].offscreen && edgeClipped.markers[0].x < 25);
    memory.put(root + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0, 0.0, 0.0});
    memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0x20000000});
    assert(Winshipping::Ps4::projectPickupPreview(memory, pickups, camera, OverlayViewport{1280, 720}).attachedSkipped == 1);
    memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    memory.put(actor + Offsets::PickupFlags, Offsets::PickupPickedUpMask);
    assert(Winshipping::Ps4::projectPickupPreview(memory, pickups, camera, OverlayViewport{1280, 720}).staleSkipped == 1);
    memory.put(actor + Offsets::PickupFlags, std::uint8_t{0});
    memory.put(actor + Offsets::ActorRootComponent, std::uint64_t{0x20000000});
    assert(Winshipping::Ps4::projectPickupPreview(memory, pickups, camera, OverlayViewport{1280, 720}).staleSkipped == 1);

    FixtureMemory denseMemory;
    Winshipping::Ps4::PickupProbeResult densePickups;
    for (std::uint64_t index = 0; index < 64; ++index) {
        const std::uint64_t itemActor = 0x30000000 + index * 0x10000;
        const std::uint64_t itemRoot = 0x40000000 + index * 0x10000;
        const std::uint64_t itemDefinition = 0x50000000 + index * 0x10000;
        denseMemory.fill(itemActor + Offsets::ActorRootComponent, Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition - Offsets::ActorRootComponent + sizeof(std::uint64_t));
        denseMemory.fill(itemRoot + Offsets::SceneComponentAttachParent, Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent + sizeof(Winshipping::Overlay::Vector3));
        denseMemory.put(itemActor + Offsets::ActorRootComponent, itemRoot);
        denseMemory.put(itemActor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, itemDefinition);
        denseMemory.put(itemActor + Offsets::PickupFlags, std::uint8_t{0});
        denseMemory.put(itemRoot + Offsets::SceneComponentAttachParent, std::uint64_t{0});
        denseMemory.put(itemRoot + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000.0, 0.0, 0.0});
        densePickups.pickups.push_back({itemActor, itemRoot, itemDefinition, "Potion", Unreal::ItemRarity::Common, Winshipping::Overlay::Vector3{1000.0, 0.0, 0.0}, true, false});
    }
    Winshipping::Ps4::PickupProjectionCache projectionCache;
    const auto sampled = Winshipping::Ps4::PickupProjectionCache::Clock::now();
    projectionCache.resetForWorld(0x60000000, 0x70000000);
    projectionCache.seedFromProbe(densePickups, sampled);
    auto densePreview = projectionCache.project(denseMemory, densePickups, camera, OverlayViewport{1280, 720}, sampled);
    assert(densePreview.markers.size() == 64 && denseMemory.reads == 64);
    auto movedCamera = camera;
    movedCamera.view.location.y = 100.0;
    densePreview = projectionCache.project(denseMemory, densePickups, movedCamera, OverlayViewport{1280, 720}, sampled + std::chrono::milliseconds(1));
    assert(densePreview.markers.size() == 64 && denseMemory.reads == 128 && densePreview.markers.front().x < 640);
    denseMemory.put(densePickups.pickups.front().actor + Offsets::PickupFlags, Offsets::PickupPickedUpMask);
    densePreview = projectionCache.project(denseMemory, densePickups, camera, OverlayViewport{1280, 720}, sampled + std::chrono::milliseconds(2));
    assert(densePreview.markers.size() == 63 && denseMemory.reads == 191);
    projectionCache.resetForWorld(0x60000001, 0x70000000);
    densePreview = projectionCache.project(denseMemory, densePickups, camera, OverlayViewport{1280, 720}, sampled + std::chrono::milliseconds(3));
    assert(densePreview.markers.size() == 31 && densePreview.staleSkipped == 33);
    densePreview = projectionCache.project(denseMemory, densePickups, camera, OverlayViewport{1280, 720}, sampled + std::chrono::seconds(3));
    assert(densePreview.markers.size() == 32 && densePreview.staleSkipped == 32);
    assert(projectionCache.project(denseMemory, {}, camera, OverlayViewport{1280, 720}, sampled + std::chrono::seconds(3)).markers.empty());
    std::cout << "PS4 pickup preview tests passed\n";
}
