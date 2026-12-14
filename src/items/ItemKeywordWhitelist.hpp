#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Winshipping::Items {

using ItemKeywords = std::vector<std::string>;

bool addItemKeyword(ItemKeywords& keywords, std::string_view keyword);
bool removeItemKeyword(ItemKeywords& keywords, std::string_view keyword);
bool itemMatchesKeyword(const ItemKeywords& keywords, std::string_view itemName);
bool itemVisibleAtDistance(double distanceMeters, double maxDistanceMeters, bool keywordMatch);
std::string encodeItemKeyword(std::string_view keyword);
std::optional<std::string> decodeItemKeyword(std::string_view encoded);

}
