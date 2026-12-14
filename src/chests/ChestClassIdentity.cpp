#include "chests/ChestClassIdentity.hpp"

namespace Winshipping::Chests {
namespace {

bool endsWith(std::string_view text, std::string_view suffix) { return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix; }

}

std::optional<bool> chestRarityFromName(std::string_view name) {
    if (name == "AlwaysSpawn_NormalChest_C") return false;
    if (name == "AlwaysSpawn_RareChest_C") return true;
    if (name == "Tiered_Chest_5_Child_C") return true;
    if (name == "BP_ChampionVault_Chest_C") return false;
    if (name.rfind("Tiered_Chest_", 0) == 0 && endsWith(name, "_C")) return false;
    return std::nullopt;
}

bool isRareChestLootTierGroup(std::string_view name) { return name == "Loot_ApolloTreasure_Rare"; }

bool isSandSpawnerName(std::string_view name) { return name == "B_Athena_BuriedChest_Sand_Spawner_C"; }

}
