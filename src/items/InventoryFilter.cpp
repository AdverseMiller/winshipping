#include "items/InventoryFilter.hpp"

namespace Winshipping::Items {
namespace {

std::string itemKey(std::string_view name) {
    std::string result;
    result.reserve(name.size());
    bool pendingSpace = false;
    for (const unsigned char byte : name) {
        if (byte == ' ' || byte == '\t') { pendingSpace = !result.empty(); continue; }
        if (pendingSpace) result.push_back(' ');
        pendingSpace = false;
        result.push_back(byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte + ('a' - 'A')) : static_cast<char>(byte));
    }
    return result;
}

}

void InventoryFilter::replace(const std::vector<OwnedItem>& items) {
    highestRarity_.clear();
    for (const auto& item : items) {
        const std::string key = itemKey(item.name);
        if (key.empty()) continue;
        const auto found = highestRarity_.find(key);
        if (found == highestRarity_.end() || found->second < item.rarity) highestRarity_[key] = item.rarity;
    }
}

void InventoryFilter::clear() { highestRarity_.clear(); }

bool InventoryFilter::shouldShow(std::string_view name, std::optional<Unreal::ItemRarity> rarity) const {
    if (!rarity) return true;
    const auto found = highestRarity_.find(itemKey(name));
    return found == highestRarity_.end() || found->second < *rarity;
}

}
