#include "platform/ps4/game/RuntimeItems.hpp"

#include <cassert>
#include <vector>

int main() {
    MenuSettings settings;
    const std::vector<Unreal::ItemMarker> markers{{"Suppressed Submachine Gun", Unreal::ItemRarity::Rare, 150.0, 20, 30, 1}, {"Shield Potion", Unreal::ItemRarity::Rare, 20.0, 20, 30, 2}, {"Ammo: Light Bullets", Unreal::ItemRarity::Rare, 20.0, 20, 30, 3}, {"Common Pistol", Unreal::ItemRarity::Common, 20.0, 20, 30, 4}};
    assert(Winshipping::Ps4::Game::filterRuntimeItems(markers, settings).empty());
    settings.itemOverlayEnabled = true;
    settings.itemMinimumRarity = Unreal::ItemRarity::Rare;
    settings.itemKeywords = {"suppressed"};
    settings.itemMaxDistanceMeters = 75.0;
    settings.itemBlacklist = {"Shield Potion"};
    auto selected = Winshipping::Ps4::Game::filterRuntimeItems(markers, settings);
    assert(selected.size() == 1 && selected[0].name == "Suppressed Submachine Gun" && selected[0].keywordMatched);
    settings.itemIncludeAmmo = true;
    selected = Winshipping::Ps4::Game::filterRuntimeItems(markers, settings);
    assert(selected.size() == 2 && selected[1].name == "Ammo: Light Bullets");
    settings.itemExcludeSelectedRarityWeapons = true;
    selected = Winshipping::Ps4::Game::filterRuntimeItems(markers, settings, {1});
    assert(selected.size() == 1 && selected[0].name == "Ammo: Light Bullets");
}
