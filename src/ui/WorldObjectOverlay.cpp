#include "ui/WorldObjectOverlay.hpp"

#include "overlay/Color.hpp"
#include "ui/BitmapFont.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Winshipping::Ui {
namespace {

std::uint32_t color(RgbColor value) { return rgbToA2R10G10B10(value); }

std::uint32_t rarityColor(std::optional<Unreal::ItemRarity> rarity) {
    constexpr std::array<RgbColor, 8> colors{{{160, 173, 183}, {83, 197, 125}, {74, 147, 230}, {166, 94, 228}, {238, 174, 56}, {235, 112, 58}, {221, 81, 164}, {244, 240, 230}}};
    if (!rarity) return color({95, 201, 211});
    return color(colors[static_cast<std::size_t>(*rarity)]);
}

std::string_view rarityName(std::optional<Unreal::ItemRarity> rarity) {
    constexpr std::array<std::string_view, 8> names{"BEST: COMMON", "BEST: UNCOMMON", "BEST: RARE", "BEST: EPIC", "BEST: LEGENDARY", "BEST: MYTHIC", "BEST: TRANSCENDENT", "BEST: UNATTAINABLE"};
    if (!rarity) return "STOCK LOADING";
    return names[static_cast<std::size_t>(*rarity)];
}

std::string distanceLabel(double meters) {
    char text[24]{};
    if (meters < 1000.0) std::snprintf(text, sizeof(text), "%.0f m", meters);
    else if (meters < 100000.0) std::snprintf(text, sizeof(text), "%.1f km", meters / 1000.0);
    else if (meters < 9999000.0) std::snprintf(text, sizeof(text), "%.0f km", meters / 1000.0);
    else return "FAR";
    return text;
}

std::shared_ptr<const Vancar::Ui::UiBitmap> smallText(std::string_view text, std::uint32_t ink) {
    static std::unordered_map<std::string, std::shared_ptr<const Vancar::Ui::UiBitmap>> cache;
    std::string key(text);
    key.push_back('\0');
    key += std::to_string(ink);
    if (const auto found = cache.find(key); found != cache.end()) return found->second;
    const int fullWidth = Vancar::Ui::bitmapTextWidth(text);
    const int height = Vancar::Ui::BitmapGlyphHeight;
    std::vector<std::uint8_t> full(static_cast<std::size_t>(fullWidth) * height);
    int cursor = 0;
    for (char character : text) {
        const int advance = Vancar::Ui::bitmapGlyphAdvance(character);
        for (int row = 0; row < height; ++row) {
            for (int column = 0; column < advance; ++column) {
                if (cursor + column >= fullWidth) continue;
                full[static_cast<std::size_t>(row) * fullWidth + cursor + column] = Vancar::Ui::bitmapGlyphAlpha(character, static_cast<unsigned>(row), static_cast<unsigned>(column));
            }
        }
        cursor += advance;
    }
    auto bitmap = std::make_shared<Vancar::Ui::UiBitmap>();
    bitmap->width = static_cast<unsigned>((fullWidth + 1) / 2);
    bitmap->height = static_cast<unsigned>((height + 1) / 2);
    bitmap->pixels.resize(static_cast<std::size_t>(bitmap->width) * bitmap->height);
    for (unsigned y = 0; y < bitmap->height; ++y) {
        for (unsigned x = 0; x < bitmap->width; ++x) {
            unsigned sum = 0;
            unsigned peak = 0;
            for (unsigned dy = 0; dy < 2; ++dy) {
                for (unsigned dx = 0; dx < 2; ++dx) {
                    const unsigned sourceX = x * 2 + dx;
                    const unsigned sourceY = y * 2 + dy;
                    if (sourceX >= static_cast<unsigned>(fullWidth) || sourceY >= static_cast<unsigned>(height)) continue;
                    const unsigned alpha = full[static_cast<std::size_t>(sourceY) * fullWidth + sourceX];
                    sum += alpha;
                    peak = std::max(peak, alpha);
                }
            }
            const unsigned alpha = (sum + peak * 2 + 3) / 6;
            const unsigned opacity = (alpha * 3 + 127) / 255;
            if (opacity) bitmap->pixels[static_cast<std::size_t>(y) * bitmap->width + x] = (ink & 0x3FFFFFFFU) | (opacity << 30U);
        }
    }
    return cache.emplace(std::move(key), std::move(bitmap)).first->second;
}

void drawVehicleIcon(Vancar::Ui::UiDrawList& draw, int left, int top, std::uint32_t accent, std::uint32_t background) {
    draw.addRoundedRectangle(left + 11, top + 11, 19, 9, 3, accent);
    draw.addRoundedRectangle(left + 7, top + 16, 27, 9, 3, accent);
    draw.addRoundedRectangle(left + 11, top + 23, 6, 5, 2, background);
    draw.addRoundedRectangle(left + 25, top + 23, 6, 5, 2, background);
}

void drawVendingIcon(Vancar::Ui::UiDrawList& draw, int left, int top, std::uint32_t accent, std::uint32_t background) {
    draw.addRoundedRectangle(left + 12, top + 8, 17, 25, 3, accent);
    draw.addRoundedRectangle(left + 14, top + 11, 10, 13, 2, background);
    draw.addFilledRectangle(left + 16, top + 27, 9, 3, background);
    draw.addFilledRectangle(left + 26, top + 14, 2, 3, background);
}

}

void drawWorldObjectMarkers(Vancar::Ui::UiDrawList& draw, const std::vector<Unreal::WorldObjectMarker>& markers, int screenWidth, int screenHeight) {
    constexpr int cardHeight = 38;
    const std::uint32_t background = color({22, 32, 43});
    for (const auto& marker : markers) {
        const bool vehicle = marker.kind == Unreal::WorldObjectKind::Vehicle;
        const auto category = Winshipping::World::vehicleCategoryForType(marker.vehicleType);
        const std::string_view vehicleLabel = Winshipping::World::vehicleCategoryLabels()[static_cast<std::size_t>(category)];
        const auto title = smallText(vehicle ? vehicleLabel : "VENDING MACHINE", color({236, 245, 247}));
        const int width = vehicle ? std::max(112, 49 + static_cast<int>(title->width)) : 154;
        if (screenWidth < width + 4 || screenHeight < cardHeight + 14) continue;
        const bool below = marker.y < cardHeight + 12;
        const int left = std::clamp(marker.x - width / 2, 2, screenWidth - width - 2);
        const int top = std::clamp(below ? marker.y + 8 : marker.y - cardHeight - 8, 2, screenHeight - cardHeight - 2);
        const int stemX = std::clamp(marker.x, left + 9, left + width - 9);
        const std::uint32_t accent = vehicle ? color({91, 212, 218}) : rarityColor(marker.rarity);
        draw.addRoundedRectangle(left, top, width, cardHeight, 8, background);
        if (vehicle) drawVehicleIcon(draw, left, top, accent, background);
        else drawVendingIcon(draw, left, top, accent, background);
        draw.addBitmap(left + 43, top + 6, title);
        if (vehicle) {
            draw.addBitmap(left + 43, top + 22, smallText(distanceLabel(marker.distanceMeters), accent));
        } else draw.addBitmap(left + 43, top + 22, smallText(rarityName(marker.rarity), accent));
        if (below) draw.addLine(marker.x, marker.y + 3, stemX, top - 1, 1, accent);
        else draw.addLine(stemX, top + cardHeight, marker.x, marker.y - 3, 1, accent);
        draw.addRoundedRectangle(marker.x - 2, marker.y - 2, 5, 5, 2, accent);
    }
}

}
