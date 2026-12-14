#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace Unreal { struct ItemMarker; }

namespace Winshipping::Items {

using ItemBlacklist = std::vector<std::string>;
using ItemBlacklistKeys = std::unordered_set<std::string>;

ItemBlacklistKeys blacklistKeys(const ItemBlacklist& entries);
bool blacklisted(const ItemBlacklist& entries, std::string_view itemName);
bool blacklisted(const ItemBlacklistKeys& entries, std::string_view itemName);
bool addBlacklistItem(ItemBlacklist& entries, std::string_view itemName);
bool removeBlacklistItem(ItemBlacklist& entries, std::string_view itemName);
std::string encodeBlacklistItem(std::string_view itemName);
std::optional<std::string> decodeBlacklistItem(std::string_view encoded);
std::optional<std::string> itemAtCrosshair(const std::vector<Unreal::ItemMarker>& markers, std::uint16_t screenWidth, std::uint16_t screenHeight);

}
