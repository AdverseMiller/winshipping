#include "chests/ChestClassIdentity.hpp"

#include <cassert>
#include <iostream>

int main() {
    using Winshipping::Chests::chestRarityFromName;
    using Winshipping::Chests::isRareChestLootTierGroup;
    assert(chestRarityFromName("Tiered_Chest_Athena_C") == false);
    assert(chestRarityFromName("Tiered_Chest_6_Figment_C") == false);
    assert(chestRarityFromName("AlwaysSpawn_NormalChest_C") == false);
    assert(chestRarityFromName("AlwaysSpawn_RareChest_C") == true);
    assert(chestRarityFromName("Tiered_Chest_5_Child_C") == true);
    assert(chestRarityFromName("BP_ChampionVault_Chest_C") == false);
    assert(isRareChestLootTierGroup("Loot_ApolloTreasure_Rare"));
    assert(!isRareChestLootTierGroup("Loot_ApolloRodBox"));
    assert(!chestRarityFromName("Tiered_Ammo_Figment_C").has_value());
    assert(!chestRarityFromName("Tiered_Ammo_Athena_C").has_value());
    assert(!chestRarityFromName("FoodBox_Produce_Athena_C").has_value());
    assert(!chestRarityFromName("Barrel_FishingRod_Container_Athena_C").has_value());
    std::cout << "chest class identity tests passed\n";
}
