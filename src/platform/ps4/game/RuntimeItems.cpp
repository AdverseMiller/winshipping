#include "platform/ps4/game/RuntimeItems.hpp"

#include "items/AmmoPickup.hpp"
#include "items/ItemBlacklist.hpp"
#include "items/ItemKeywordWhitelist.hpp"
#include "items/ItemRarityFilter.hpp"

#include <utility>

namespace Winshipping::Ps4::Game {

std::vector<Unreal::ItemMarker> filterRuntimeItems(const std::vector<Unreal::ItemMarker>& markers, const MenuSettings& settings, const std::unordered_set<std::uint64_t>& weaponActors) {
    std::vector<Unreal::ItemMarker> visible;
    if (!settings.itemOverlayEnabled) return visible;
    const auto blacklist = Items::blacklistKeys(settings.itemBlacklist);
    visible.reserve(markers.size());
    for (const auto& marker : markers) {
        if (Items::blacklisted(blacklist, marker.name) || !Items::shouldDisplayPickup(marker.name, settings.itemIncludeAmmo) || !Items::meetsLootRarityFilter(marker.rarity, settings.itemMinimumRarity, settings.itemExcludeSelectedRarityWeapons, weaponActors.count(marker.actor) != 0)) continue;
        const bool keyword = Items::itemMatchesKeyword(settings.itemKeywords, marker.name);
        if (!Items::itemVisibleAtDistance(marker.distanceMeters, settings.itemMaxDistanceMeters, keyword)) continue;
        auto selected = marker;
        selected.keywordMatched = keyword;
        visible.push_back(std::move(selected));
    }
    return visible;
}

}
