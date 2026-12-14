#include "ui/ItemOverlay.hpp"
#include "items/AmmoPickup.hpp"

#include "overlay/Color.hpp"
#include "ui/BitmapFont.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace Winshipping::Ui {
namespace {

std::uint32_t color(RgbColor value) { return rgbToA2R10G10B10(value); }

RgbColor rarityColor(std::optional<Unreal::ItemRarity> rarity) {
    if (!rarity) return {126, 142, 157};
    switch (*rarity) {
        case Unreal::ItemRarity::Common: return {177, 190, 203};
        case Unreal::ItemRarity::Uncommon: return {83, 203, 119};
        case Unreal::ItemRarity::Rare: return {68, 159, 245};
        case Unreal::ItemRarity::Epic: return {184, 93, 236};
        case Unreal::ItemRarity::Legendary: return {245, 159, 64};
        case Unreal::ItemRarity::Mythic: return {242, 202, 90};
        case Unreal::ItemRarity::Transcendent: return {112, 236, 215};
        case Unreal::ItemRarity::Unattainable: return {235, 92, 116};
    }
    return {126, 142, 157};
}

std::string itemInitials(std::string_view name) {
    std::string label;
    bool wordStart = true;
    for (unsigned char character : name) {
        if (!std::isalnum(character)) { wordStart = true; continue; }
        if (wordStart && label.size() < 3) label += static_cast<char>(std::toupper(character));
        wordStart = false;
    }
    if (label.empty()) label = "ITEM";
    return label;
}

}

void drawItemMarkers(Vancar::Ui::UiDrawList& draw, ItemIconCatalog& icons, const std::vector<Unreal::ItemMarker>& markers, int screenWidth, int screenHeight, bool keywordTracers) {
    if (screenWidth < 50 || screenHeight < 54) return;
    if (keywordTracers) {
        for (const Unreal::ItemMarker& marker : markers) {
            if (!marker.keywordMatched) continue;
            draw.addLine(screenWidth / 2, screenHeight / 2, marker.x, marker.offscreen ? marker.y : marker.y - 27, 1, color({238, 204, 108}));
        }
    }
    for (const Unreal::ItemMarker& marker : markers) {
        if (marker.offscreen) continue;
        const int x = marker.x - 25;
        const int y = marker.y - 50;
        const std::uint32_t accent = color(rarityColor(marker.rarity));
        draw.addFilledRectangle(x + 2, y + 3, 50, 46, color({4, 8, 14}));
        draw.addRoundedRectangle(x, y, 50, 46, 6, accent);
        draw.addFilledRectangle(x + 3, y + 2, 44, 2, color({229, 239, 244}));
        const std::string_view ammoIcon = Items::ammoPickupCatalogName(marker.name);
        const auto icon = icons.find(ammoIcon.empty() ? std::string_view(marker.name) : ammoIcon);
        if (icon) draw.addBitmap(x + 5, y + 4, icon);
        else {
            const std::string label = itemInitials(marker.name);
            const int width = Vancar::Ui::bitmapTextWidth(label);
            draw.addText(x + std::max(2, (50 - width) / 2), y + 13, 46, 20, label, color({239, 247, 251}));
        }
    }
}

}
