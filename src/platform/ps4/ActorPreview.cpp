#include "platform/ps4/ActorPreview.hpp"

#include "Offsets.hpp"
#include "math/Finite.hpp"
#include "overlay/Projection.hpp"

#include <array>
#include <cmath>
#include <cstring>

namespace Winshipping::Ps4 {
namespace {

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool validPosition(const Overlay::Vector3& point) { return Math::isFinite(point.x) && Math::isFinite(point.y) && Math::isFinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }

constexpr std::size_t RootWindowBytes = Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent + sizeof(Overlay::Vector3);
static_assert(Offsets::SceneComponentRelativeLocation > Offsets::SceneComponentAttachParent && RootWindowBytes <= 4096);
static_assert(Offsets::BuildingContainerBuriedFlags == Offsets::BuildingContainerSearchedFlags + 1);

bool readRootSnapshot(ProcessMemory& memory, std::uint64_t root, std::uint64_t& parent, Overlay::Vector3& position) {
    std::array<std::uint8_t, RootWindowBytes> window{};
    if (memory.read(root + Offsets::SceneComponentAttachParent, MutableBytes{window}) == 0) {
        std::memcpy(&parent, window.data(), sizeof(parent));
        std::memcpy(&position, window.data() + Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent, sizeof(position));
        return true;
    }
    return read(memory, root + Offsets::SceneComponentAttachParent, parent) && read(memory, root + Offsets::SceneComponentRelativeLocation, position);
}

bool visibleState(ProcessMemory& memory, const ActorProbeEntry& entry) {
    if (entry.kind == ActorKind::Chest) {
        std::uint8_t searched{};
        std::uint8_t buried{};
        std::array<std::uint8_t, 2> flags{};
        if (read(memory, entry.actor + Offsets::BuildingContainerSearchedFlags, flags)) { searched = flags[0]; buried = flags[1]; }
        else if (!read(memory, entry.actor + Offsets::BuildingContainerSearchedFlags, searched) || !read(memory, entry.actor + Offsets::BuildingContainerBuriedFlags, buried)) return false;
        return !(searched & Offsets::BuildingContainerSearchedMask) && (entry.rareChest || (buried & Offsets::BuildingContainerBuriedMask));
    }
    if (entry.kind == ActorKind::Vehicle) {
        std::uint8_t occupancy{};
        return read(memory, entry.actor + Offsets::AthenaVehicleOccupancyFlags, occupancy) && !(occupancy & (Offsets::AthenaVehicleHasDriverMask | Offsets::AthenaVehicleHasPassengersMask));
    }
    if (entry.kind == ActorKind::Llama) {
        float spawnOffset{};
        return entry.llamaSpawnOffset && read(memory, entry.actor + Offsets::AthenaSupplyDropSpawnOffsetZ, spawnOffset) && Math::isFinite(spawnOffset) && __builtin_fabsf(spawnOffset - *entry.llamaSpawnOffset) < 0.01f;
    }
    return true;
}

}

ActorPreviewResult projectActorPreview(ProcessMemory& memory, const ActorProbeResult& actors, const CameraSnapshot& camera, OverlayViewport viewport) {
    ActorPreviewResult result;
    if (!viewport) return result;
    for (const ActorProbeEntry& entry : actors.actors) {
        if (!validPointer(entry.actor) || !validPointer(entry.type) || !validPointer(entry.root) || !entry.relativePosition) continue;
        std::uint64_t type{};
        std::uint64_t root{};
        std::uint64_t parent{};
        Overlay::Vector3 position{};
        if (!read(memory, entry.actor + Offsets::ObjectClass, type) || type != entry.type || !read(memory, entry.actor + Offsets::ActorRootComponent, root) || root != entry.root) { ++result.staleSkipped; continue; }
        if (!visibleState(memory, entry)) { ++result.stateSkipped; continue; }
        if (!readRootSnapshot(memory, root, parent, position)) { ++result.staleSkipped; continue; }
        if (parent) { ++result.attachedSkipped; continue; }
        if (!validPosition(position)) { ++result.positionSkipped; continue; }
        const auto screen = Overlay::worldToScreen(position, camera.view, static_cast<std::uint16_t>(viewport.width), static_cast<std::uint16_t>(viewport.height));
        if (!screen) { ++result.projectionSkipped; continue; }
        if (screen->first < 0 || screen->first >= viewport.width || screen->second < 0 || screen->second >= viewport.height) { ++result.offscreenSkipped; continue; }
        const double dx = position.x - camera.view.location.x;
        const double dy = position.y - camera.view.location.y;
        const double dz = position.z - camera.view.location.z;
        result.markers.push_back(ActorPreviewMarker{entry.actor, entry.kind, entry.className, static_cast<int>(std::lround(screen->first)), static_cast<int>(std::lround(screen->second)), std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0});
    }
    return result;
}

}
