#include "items/InventoryFilter.hpp"

#include <cassert>
#include <iostream>

int main() {
    Winshipping::Items::InventoryFilter filter;
    filter.replace({{"Assault Rifle  ", Unreal::ItemRarity::Legendary}, {"Assault Rifle", Unreal::ItemRarity::Rare}, {"Shield Potion", Unreal::ItemRarity::Rare}});
    assert(!filter.shouldShow("assault  rifle", Unreal::ItemRarity::Legendary));
    assert(!filter.shouldShow("Assault Rifle", Unreal::ItemRarity::Epic));
    assert(filter.shouldShow("Assault Rifle", Unreal::ItemRarity::Mythic));
    assert(filter.shouldShow("Other Rifle", Unreal::ItemRarity::Common));
    assert(filter.shouldShow("Assault Rifle", std::nullopt));
    filter.replace({{"Assault Rifle", Unreal::ItemRarity::Uncommon}});
    assert(filter.shouldShow("Assault Rifle", Unreal::ItemRarity::Rare));
    filter.clear();
    assert(filter.shouldShow("Assault Rifle", Unreal::ItemRarity::Common));
    std::cout << "inventory filter tests passed\n";
}
