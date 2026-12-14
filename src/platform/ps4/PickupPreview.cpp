#include "platform/ps4/PickupPreview.hpp"

#include "Offsets.hpp"
#include "items/ItemTracerProjection.hpp"
#include "math/Finite.hpp"
#include "overlay/Projection.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace Winshipping::Ps4 {
namespace {

constexpr std::size_t ActorFieldSpanBytes = Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition - Offsets::ActorRootComponent + sizeof(std::uint64_t);
constexpr std::size_t RootFieldSpanBytes = Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent + sizeof(Overlay::Vector3);
constexpr std::size_t MaximumValidationsPerFrame = 32;
constexpr auto MaximumPositionAge = std::chrono::seconds(2);
static_assert(Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition > Offsets::PickupFlags && Offsets::PickupFlags > Offsets::ActorRootComponent && ActorFieldSpanBytes <= 512);
static_assert(Offsets::SceneComponentRelativeLocation > Offsets::SceneComponentAttachParent && RootFieldSpanBytes <= 256);

bool validPointer(std::uint64_t pointer) { return pointer >= 0x10000 && pointer <= 0x00007FFFFFFFFFFFULL && (pointer & 7U) == 0; }

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool readActorFields(ProcessMemory& memory, std::uint64_t actor, std::uint64_t& root, std::uint64_t& definition, std::uint8_t& flags) {
    std::array<std::uint8_t, ActorFieldSpanBytes> fields{};
    if (memory.read(actor + Offsets::ActorRootComponent, MutableBytes{fields}) == 0) {
        std::memcpy(&root, fields.data(), sizeof(root));
        std::memcpy(&flags, fields.data() + Offsets::PickupFlags - Offsets::ActorRootComponent, sizeof(flags));
        std::memcpy(&definition, fields.data() + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition - Offsets::ActorRootComponent, sizeof(definition));
        return true;
    }
    root = 0;
    definition = 0;
    flags = 0;
    return read(memory, actor + Offsets::ActorRootComponent, root) && read(memory, actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, definition) && read(memory, actor + Offsets::PickupFlags, flags);
}

bool readRootFields(ProcessMemory& memory, std::uint64_t root, std::uint64_t& parent, Overlay::Vector3& position) {
    std::array<std::uint8_t, RootFieldSpanBytes> fields{};
    if (memory.read(root + Offsets::SceneComponentAttachParent, MutableBytes{fields}) == 0) {
        std::memcpy(&parent, fields.data(), sizeof(parent));
        std::memcpy(&position, fields.data() + Offsets::SceneComponentRelativeLocation - Offsets::SceneComponentAttachParent, sizeof(position));
        return true;
    }
    parent = 0;
    position = {};
    return read(memory, root + Offsets::SceneComponentAttachParent, parent) && read(memory, root + Offsets::SceneComponentRelativeLocation, position);
}

bool validPosition(const Overlay::Vector3& point) { return Math::isFinite(point.x) && Math::isFinite(point.y) && Math::isFinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }

void appendProjectedPickup(PickupPreviewResult& result, const PickupProbeEntry& pickup, const Overlay::Vector3& position, const CameraSnapshot& camera, OverlayViewport viewport, const Items::ItemKeywords& keywords, bool keywordTracers) {
    const double dx = position.x - camera.view.location.x;
    const double dy = position.y - camera.view.location.y;
    const double dz = position.z - camera.view.location.z;
    const double distance = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0;
    const bool keyword = Items::itemMatchesKeyword(keywords, pickup.name);
    const auto projected = Overlay::worldToScreen(position, camera.view, static_cast<std::uint16_t>(viewport.width), static_cast<std::uint16_t>(viewport.height));
    if (projected && projected->first >= 25.0 && projected->first <= viewport.width - 25.0 && projected->second >= 55.0 && projected->second <= viewport.height - 25.0) { result.markers.push_back(Unreal::ItemMarker{pickup.name, pickup.rarity, distance, static_cast<int>(std::lround(projected->first)), static_cast<int>(std::lround(projected->second)), pickup.actor, keyword, false}); if (pickup.isWeapon) result.weaponActors.insert(pickup.actor); return; }
    if (keyword && keywordTracers) {
        const auto relative = Overlay::cameraRelativePoint(position, camera.view);
        const auto edge = Items::itemTracerEdge(relative.horizontal, relative.vertical, viewport.width, viewport.height);
        if (edge) { result.markers.push_back(Unreal::ItemMarker{pickup.name, pickup.rarity, distance, edge->first, edge->second, pickup.actor, true, true}); if (pickup.isWeapon) result.weaponActors.insert(pickup.actor); return; }
    }
    if (projected) ++result.offscreenSkipped;
    else ++result.projectionSkipped;
}

}

PickupPreviewResult projectPickupPreview(ProcessMemory& memory, const PickupProbeResult& pickups, const CameraSnapshot& camera, OverlayViewport viewport, const Items::ItemKeywords& keywords, bool keywordTracers) {
    PickupPreviewResult result;
    if (!viewport) return result;
    for (const PickupProbeEntry& pickup : pickups.pickups) {
        if (!validPointer(pickup.actor) || !validPointer(pickup.root) || !validPointer(pickup.definition)) continue;
        std::uint64_t root{};
        std::uint64_t definition{};
        std::uint64_t parent{};
        std::uint8_t flags{};
        Overlay::Vector3 position{};
        if (!readActorFields(memory, pickup.actor, root, definition, flags) || root != pickup.root || definition != pickup.definition || (flags & Offsets::PickupPickedUpMask) || !readRootFields(memory, root, parent, position)) { ++result.staleSkipped; continue; }
        if (parent) { ++result.attachedSkipped; continue; }
        if (!validPosition(position)) { ++result.invalidPositionSkipped; continue; }
        appendProjectedPickup(result, pickup, position, camera, viewport, keywords, keywordTracers);
    }
    return result;
}

void PickupProjectionCache::clear() {
    world_ = 0;
    gameState_ = 0;
    nextValidationIndex_ = 0;
    nextPrune_ = {};
    positions_.clear();
}

void PickupProjectionCache::resetForWorld(std::uint64_t world, std::uint64_t gameState) {
    if (world_ == world && gameState_ == gameState) return;
    clear();
    world_ = world;
    gameState_ = gameState;
}

void PickupProjectionCache::seedFromProbe(const PickupProbeResult& pickups, Clock::time_point now) {
    for (const PickupProbeEntry& pickup : pickups.pickups) {
        if (!validPointer(pickup.actor) || !validPointer(pickup.root) || !validPointer(pickup.definition) || !pickup.unattached || !pickup.relativePosition || !validPosition(*pickup.relativePosition)) continue;
        positions_.insert_or_assign(pickup.actor, Position{pickup.root, pickup.definition, *pickup.relativePosition, now});
    }
}

PickupPreviewResult PickupProjectionCache::project(ProcessMemory& memory, const PickupProbeResult& pickups, const CameraSnapshot& camera, OverlayViewport viewport, Clock::time_point now, const Items::ItemKeywords& keywords, bool keywordTracers) {
    PickupPreviewResult result;
    if (!viewport) return result;
    if (pickups.pickups.empty()) { positions_.clear(); nextValidationIndex_ = 0; return result; }
    if (now >= nextPrune_) {
        for (auto entry = positions_.begin(); entry != positions_.end();) {
            if (now < entry->second.checkedAt || now - entry->second.checkedAt > MaximumPositionAge) entry = positions_.erase(entry);
            else ++entry;
        }
        nextPrune_ = now + std::chrono::seconds(1);
    }
    const std::size_t count = pickups.pickups.size();
    const std::size_t validations = std::min(count, MaximumValidationsPerFrame);
    for (std::size_t offset = 0; offset < validations; ++offset) {
        const PickupProbeEntry& pickup = pickups.pickups[(nextValidationIndex_ + offset) % count];
        if (!validPointer(pickup.actor) || !validPointer(pickup.root) || !validPointer(pickup.definition)) { positions_.erase(pickup.actor); continue; }
        std::uint64_t root{};
        std::uint64_t definition{};
        std::uint64_t parent{};
        std::uint8_t flags{};
        Overlay::Vector3 position{};
        if (!readActorFields(memory, pickup.actor, root, definition, flags) || root != pickup.root || definition != pickup.definition || (flags & Offsets::PickupPickedUpMask) || !readRootFields(memory, root, parent, position) || parent || !validPosition(position)) { positions_.erase(pickup.actor); continue; }
        positions_.insert_or_assign(pickup.actor, Position{root, definition, position, now});
    }
    nextValidationIndex_ = (nextValidationIndex_ + validations) % count;
    for (const PickupProbeEntry& pickup : pickups.pickups) {
        const auto found = positions_.find(pickup.actor);
        if (found == positions_.end() || found->second.root != pickup.root || found->second.definition != pickup.definition || now < found->second.checkedAt || now - found->second.checkedAt > MaximumPositionAge) { ++result.staleSkipped; continue; }
        appendProjectedPickup(result, pickup, found->second.location, camera, viewport, keywords, keywordTracers);
    }
    return result;
}

}
