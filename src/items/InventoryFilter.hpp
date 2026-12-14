#pragma once

#include "Unreal.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Winshipping::Items {

struct OwnedItem {
    std::string name;
    Unreal::ItemRarity rarity{};
};

class InventoryFilter {
public:
    void replace(const std::vector<OwnedItem>& items);
    void clear();
    bool shouldShow(std::string_view name, std::optional<Unreal::ItemRarity> rarity) const;

private:
    std::unordered_map<std::string, Unreal::ItemRarity> highestRarity_;
};

}
