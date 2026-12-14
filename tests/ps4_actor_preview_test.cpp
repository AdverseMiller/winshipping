#include "Offsets.hpp"
#include "platform/ps4/ActorPreview.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <unordered_map>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    static constexpr std::size_t RootWindowBytes = Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent + sizeof(Winshipping::Overlay::Vector3);
    bool rejectCombined{};
    std::size_t reads{};
    std::size_t chestPairReads{};
    std::size_t rootWindowReads{};

    int read(std::uint64_t address, MutableBytes output) override {
        ++reads;
        if (output.size() == 2) ++chestPairReads;
        if (output.size() == RootWindowBytes) ++rootWindowReads;
        if (rejectCombined && (output.size() == 2 || output.size() == RootWindowBytes)) return -1;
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

    void fill(std::uint64_t address, std::size_t count) {
        for (std::size_t index = 0; index < count; ++index) bytes_[address + index] = 0;
    }

  private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
};

}

int main() {
    FixtureMemory memory;
    Winshipping::Ps4::ActorProbeResult actors;
    for (std::size_t index = 0; index < 3; ++index) {
        const std::uint64_t actor = 0x11000000 + index * 0x10000;
        const std::uint64_t type = 0x12000000 + index * 0x10000;
        const std::uint64_t root = 0x13000000 + index * 0x10000;
        const auto kind = index == 0 ? Winshipping::Ps4::ActorKind::Chest : index == 1 ? Winshipping::Ps4::ActorKind::Vehicle : Winshipping::Ps4::ActorKind::VendingMachine;
        Winshipping::Ps4::ActorProbeEntry entry;
        entry.actor = actor;
        entry.type = type;
        entry.root = root;
        entry.kind = kind;
        entry.className = "Fixture";
        entry.relativePosition = Winshipping::Overlay::Vector3{1000.0, 100.0 * static_cast<double>(index), 0.0};
        entry.unattached = true;
        if (kind == Winshipping::Ps4::ActorKind::Chest) entry.rareChest = false;
        actors.actors.push_back(entry);
        memory.put(actor + Offsets::ObjectClass, type);
        memory.put(actor + Offsets::ActorRootComponent, root);
        memory.fill(root + Offsets::SceneComponentAttachParent, FixtureMemory::RootWindowBytes);
        memory.put(root + Offsets::SceneComponentAttachParent, std::uint64_t{0});
        memory.put(root + Offsets::SceneComponentRelativeLocation, *actors.actors.back().relativePosition);
    }
    memory.put(actors.actors[0].actor + Offsets::BuildingContainerSearchedFlags, std::uint8_t{0});
    memory.put(actors.actors[0].actor + Offsets::BuildingContainerBuriedFlags, std::uint8_t{0});
    memory.put(actors.actors[1].actor + Offsets::AthenaVehicleOccupancyFlags, std::uint8_t{0});
    const Winshipping::Ps4::CameraSnapshot camera{{{0, 0, 0}, {0, 0, 0}, 90.0}, 0, 0};
    constexpr OverlayViewport viewport{1920, 1080};
    const auto visible = Winshipping::Ps4::projectActorPreview(memory, actors, camera, viewport);
    assert(visible.markers.size() == 3 && visible.markers[0].distanceMeters >= 9.9 && visible.markers[0].distanceMeters <= 10.1);
    assert(memory.reads == 11 && memory.chestPairReads == 1 && memory.rootWindowReads == 3);
    memory.rejectCombined = true;
    const auto fallback = Winshipping::Ps4::projectActorPreview(memory, actors, camera, viewport);
    assert(fallback.markers.size() == visible.markers.size() && fallback.markers[0].x == visible.markers[0].x && fallback.markers[0].y == visible.markers[0].y);
    assert(memory.reads == 30 && memory.chestPairReads == 2 && memory.rootWindowReads == 6);
    memory.rejectCombined = false;
    memory.put(actors.actors[0].actor + Offsets::BuildingContainerSearchedFlags, Offsets::BuildingContainerSearchedMask);
    memory.put(actors.actors[1].actor + Offsets::AthenaVehicleOccupancyFlags, Offsets::AthenaVehicleHasDriverMask);
    const auto filtered = Winshipping::Ps4::projectActorPreview(memory, actors, camera, viewport);
    assert(filtered.markers.size() == 1 && filtered.stateSkipped == 2);
    memory.put(actors.actors[2].actor + Offsets::ObjectClass, std::uint64_t{0x14000000});
    const auto stale = Winshipping::Ps4::projectActorPreview(memory, actors, camera, viewport);
    assert(stale.markers.empty() && stale.staleSkipped == 1);
    std::cout << "PS4 actor preview tests passed\n";
}
