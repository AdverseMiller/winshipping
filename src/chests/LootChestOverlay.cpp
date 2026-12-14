#include "chests/LootChestOverlay.hpp"
#include "chests/ChestCard.hpp"

#include "Unreal.hpp"
#include "math/Finite.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace Winshipping::Chests {
std::vector<LootChestMarker> projectLootChests(ProcessMemory& memory, const Unreal::ActorSnapshot& snapshot, const std::vector<LootChest>& chests, double maxDistanceMeters, bool rareOnly, std::uint16_t screenWidth, std::uint16_t screenHeight) {
    std::vector<LootChestMarker> markers;
    if (!snapshot.hasLocalPosition || !screenWidth || !screenHeight || !Winshipping::Math::isFinite(maxDistanceMeters) || maxDistanceMeters <= 0.0) return markers;
    std::vector<Unreal::LlamaPosition> positions;
    std::unordered_map<std::uint64_t, std::pair<double, bool>> metadata;
    positions.reserve(chests.size());
    metadata.reserve(chests.size());
    for (const LootChest& chest : chests) {
        if (rareOnly && !chest.rare) continue;
        const double dx = chest.x - snapshot.localX;
        const double dy = chest.y - snapshot.localY;
        const double dz = chest.z - snapshot.localZ;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0;
        if (!Winshipping::Math::isFinite(distance) || distance > maxDistanceMeters) continue;
        positions.push_back(Unreal::LlamaPosition{chest.actor, chest.x, chest.y, chest.z + 48.0});
        metadata.emplace(chest.actor, std::make_pair(distance, chest.rare));
    }
    const auto projected = Unreal::projectLlamaMarkers(memory, snapshot, positions, screenWidth, screenHeight);
    markers.reserve(projected.size());
    for (const auto& marker : projected) {
        if (marker.x < 20 || marker.x > static_cast<int>(screenWidth) - 20 || marker.y < 38 || marker.y > static_cast<int>(screenHeight) - 12) continue;
        const auto found = metadata.find(marker.actor);
        if (found == metadata.end()) continue;
        markers.push_back(LootChestMarker{marker.actor, marker.x, marker.y, found->second.second, found->second.first});
    }
    std::sort(markers.begin(), markers.end(), [](const LootChestMarker& left, const LootChestMarker& right) { return left.distanceMeters < right.distanceMeters; });
    if (markers.size() > 128) markers.resize(128);
    return markers;
}

void drawLootChests(Vancar::Ui::UiDrawList& draw, const std::vector<LootChestMarker>& markers) {
    drawChestCards(draw, markers);
}

}
