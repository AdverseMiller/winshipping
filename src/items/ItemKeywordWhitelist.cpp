#include "items/ItemKeywordWhitelist.hpp"

#include <algorithm>

namespace Winshipping::Items {
namespace {

constexpr std::size_t MaximumKeywords = 64;
constexpr std::size_t MaximumKeywordBytes = 64;

std::optional<std::string> cleanKeyword(std::string_view input) {
    const auto first = input.find_first_not_of(" \t");
    if (first == std::string_view::npos) return std::nullopt;
    const auto last = input.find_last_not_of(" \t");
    input = input.substr(first, last - first + 1);
    if (input.empty() || input.size() > MaximumKeywordBytes) return std::nullopt;
    std::string result;
    result.reserve(input.size());
    bool pendingSpace{};
    for (const unsigned char byte : input) {
        if (byte < 0x20 || byte > 0x7e) {
            if (byte != '\t') return std::nullopt;
        }
        if (byte == ' ' || byte == '\t') { pendingSpace = !result.empty(); continue; }
        if (pendingSpace) result.push_back(' ');
        pendingSpace = false;
        result.push_back(byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte + ('a' - 'A')) : static_cast<char>(byte));
    }
    return result.empty() ? std::nullopt : std::optional<std::string>{std::move(result)};
}

int hexDigit(char digit) {
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
    return -1;
}

}

bool addItemKeyword(ItemKeywords& keywords, std::string_view keyword) {
    const auto cleaned = cleanKeyword(keyword);
    if (!cleaned || keywords.size() >= MaximumKeywords || std::find(keywords.begin(), keywords.end(), *cleaned) != keywords.end()) return false;
    keywords.push_back(*cleaned);
    std::sort(keywords.begin(), keywords.end());
    return true;
}

bool removeItemKeyword(ItemKeywords& keywords, std::string_view keyword) {
    const auto cleaned = cleanKeyword(keyword);
    if (!cleaned) return false;
    const auto end = std::remove(keywords.begin(), keywords.end(), *cleaned);
    if (end == keywords.end()) return false;
    keywords.erase(end, keywords.end());
    return true;
}

bool itemMatchesKeyword(const ItemKeywords& keywords, std::string_view itemName) {
    if (keywords.empty() || itemName.empty()) return false;
    const auto equalFolded = [](char left, char right) { return (left >= 'A' && left <= 'Z' ? left + ('a' - 'A') : left) == right; };
    for (const std::string& keyword : keywords) if (std::search(itemName.begin(), itemName.end(), keyword.begin(), keyword.end(), equalFolded) != itemName.end()) return true;
    return false;
}

bool itemVisibleAtDistance(double distanceMeters, double maxDistanceMeters, bool keywordMatch) {
    return distanceMeters >= 0.0 && (keywordMatch || (maxDistanceMeters > 0.0 && distanceMeters <= maxDistanceMeters));
}

std::string encodeItemKeyword(std::string_view keyword) {
    constexpr char digits[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(keyword.size() * 2);
    for (const unsigned char byte : keyword) { encoded.push_back(digits[byte >> 4]); encoded.push_back(digits[byte & 0x0f]); }
    return encoded;
}

std::optional<std::string> decodeItemKeyword(std::string_view encoded) {
    if (encoded.empty() || encoded.size() > MaximumKeywordBytes * 2 || encoded.size() % 2) return std::nullopt;
    std::string decoded;
    decoded.reserve(encoded.size() / 2);
    for (std::size_t index = 0; index < encoded.size(); index += 2) {
        const int high = hexDigit(encoded[index]);
        const int low = hexDigit(encoded[index + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        decoded.push_back(static_cast<char>((high << 4) | low));
    }
    return cleanKeyword(decoded);
}

}
