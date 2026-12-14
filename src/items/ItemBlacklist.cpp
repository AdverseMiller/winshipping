#include "items/ItemBlacklist.hpp"

#include "Unreal.hpp"

#include <algorithm>
#include <cctype>
#include <limits>

namespace Winshipping::Items {
namespace {

constexpr std::size_t MaximumEntries = 256;
constexpr std::size_t MaximumNameBytes = 128;
constexpr int SelectionRadius = 36;
constexpr int IconCenterOffsetY = 27;

std::optional<std::string> cleanName(std::string_view name) {
    const auto first = name.find_first_not_of(" \t");
    if (first == std::string_view::npos) return std::nullopt;
    const auto last = name.find_last_not_of(" \t");
    name = name.substr(first, last - first + 1);
    if (name.empty() || name.size() > MaximumNameBytes) return std::nullopt;
    for (const unsigned char byte : name) {
        if (byte < 0x20 || byte == 0x7f) return std::nullopt;
    }
    return std::string(name);
}

std::string key(std::string_view name) {
    std::string result;
    result.reserve(name.size());
    bool pendingSpace = false;
    for (const unsigned char byte : name) {
        if (byte == ' ' || byte == '\t') {
            pendingSpace = !result.empty();
            continue;
        }
        if (pendingSpace) result.push_back(' ');
        pendingSpace = false;
        result.push_back(byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte + ('a' - 'A')) : static_cast<char>(byte));
    }
    return result;
}

int hexDigit(char digit) {
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
    return -1;
}

}

ItemBlacklistKeys blacklistKeys(const ItemBlacklist& entries) {
    ItemBlacklistKeys keys;
    keys.reserve(entries.size());
    for (const std::string& entry : entries) keys.insert(key(entry));
    return keys;
}

bool blacklisted(const ItemBlacklistKeys& entries, std::string_view itemName) {
    if (itemName.empty() || entries.empty()) return false;
    return entries.find(key(itemName)) != entries.end();
}

bool blacklisted(const ItemBlacklist& entries, std::string_view itemName) {
    return blacklisted(blacklistKeys(entries), itemName);
}

bool addBlacklistItem(ItemBlacklist& entries, std::string_view itemName) {
    const auto name = cleanName(itemName);
    if (!name || entries.size() >= MaximumEntries || blacklisted(entries, *name)) return false;
    entries.push_back(*name);
    std::sort(entries.begin(), entries.end(), [](const std::string& left, const std::string& right) { return key(left) < key(right); });
    return true;
}

bool removeBlacklistItem(ItemBlacklist& entries, std::string_view itemName) {
    const std::string requested = key(itemName);
    const auto end = std::remove_if(entries.begin(), entries.end(), [&](const std::string& entry) { return key(entry) == requested; });
    if (end == entries.end()) return false;
    entries.erase(end, entries.end());
    return true;
}

std::string encodeBlacklistItem(std::string_view itemName) {
    constexpr char digits[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(itemName.size() * 2);
    for (const unsigned char byte : itemName) {
        encoded.push_back(digits[byte >> 4]);
        encoded.push_back(digits[byte & 0x0f]);
    }
    return encoded;
}

std::optional<std::string> decodeBlacklistItem(std::string_view encoded) {
    if (encoded.empty() || encoded.size() > MaximumNameBytes * 2 || encoded.size() % 2) return std::nullopt;
    std::string name;
    name.reserve(encoded.size() / 2);
    for (std::size_t index = 0; index < encoded.size(); index += 2) {
        const int high = hexDigit(encoded[index]);
        const int low = hexDigit(encoded[index + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        name.push_back(static_cast<char>((high << 4) | low));
    }
    return cleanName(name);
}

std::optional<std::string> itemAtCrosshair(const std::vector<Unreal::ItemMarker>& markers, std::uint16_t screenWidth, std::uint16_t screenHeight) {
    const int centerX = static_cast<int>(screenWidth) / 2;
    const int centerY = static_cast<int>(screenHeight) / 2;
    int bestDistanceSquared = SelectionRadius * SelectionRadius + 1;
    double bestWorldDistance = std::numeric_limits<double>::max();
    std::optional<std::string> selected;
    for (const Unreal::ItemMarker& marker : markers) {
        if (marker.offscreen) continue;
        if (!cleanName(marker.name)) continue;
        const int dx = marker.x - centerX;
        const int dy = marker.y - IconCenterOffsetY - centerY;
        const int distanceSquared = dx * dx + dy * dy;
        if (distanceSquared > SelectionRadius * SelectionRadius) continue;
        if (distanceSquared > bestDistanceSquared || (distanceSquared == bestDistanceSquared && marker.distanceMeters >= bestWorldDistance)) continue;
        bestDistanceSquared = distanceSquared;
        bestWorldDistance = marker.distanceMeters;
        selected = marker.name;
    }
    return selected;
}

}
