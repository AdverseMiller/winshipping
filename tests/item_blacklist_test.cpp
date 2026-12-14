#include "items/ItemBlacklist.hpp"
#include "Unreal.hpp"

#include <cassert>
#include <iostream>
#include <vector>

int main() {
    Winshipping::Items::ItemBlacklist entries;
    assert(Winshipping::Items::addBlacklistItem(entries, "  Tactical Submachine Gun  "));
    assert(Winshipping::Items::blacklisted(entries, "tactical  submachine gun"));
    assert(Winshipping::Items::blacklisted(Winshipping::Items::blacklistKeys(entries), "TACTICAL SUBMACHINE GUN"));
    assert(!Winshipping::Items::addBlacklistItem(entries, "TACTICAL SUBMACHINE GUN"));
    assert(!Winshipping::Items::blacklisted(entries, "Suppressed Submachine Gun"));
    const std::string encoded = Winshipping::Items::encodeBlacklistItem(entries.front());
    assert(Winshipping::Items::decodeBlacklistItem(encoded) == entries.front());
    assert(!Winshipping::Items::decodeBlacklistItem("ABC") && !Winshipping::Items::decodeBlacklistItem("GG"));
    assert(!Winshipping::Items::addBlacklistItem(entries, "bad\nname"));

    std::vector<Unreal::ItemMarker> markers;
    markers.push_back(Unreal::ItemMarker{"Tactical Submachine Gun", Unreal::ItemRarity::Rare, 20.0, 960, 567, 1});
    markers.push_back(Unreal::ItemMarker{"Shield Potion", Unreal::ItemRarity::Rare, 10.0, 980, 567, 2});
    assert(Winshipping::Items::itemAtCrosshair(markers, 1920, 1080) == "Tactical Submachine Gun");
    markers.front().x = 1000;
    assert(Winshipping::Items::itemAtCrosshair(markers, 1920, 1080) == "Shield Potion");
    markers[1].y = 700;
    assert(!Winshipping::Items::itemAtCrosshair(markers, 1920, 1080));
    markers.front().x = 960;
    markers.front().offscreen = true;
    assert(!Winshipping::Items::itemAtCrosshair(markers, 1920, 1080));
    assert(Winshipping::Items::removeBlacklistItem(entries, "TACTICAL SUBMACHINE GUN"));
    assert(entries.empty() && !Winshipping::Items::removeBlacklistItem(entries, "Tactical Submachine Gun"));
    std::cout << "item blacklist tests passed\n";
}
