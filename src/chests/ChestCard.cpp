#include "chests/ChestCard.hpp"

#include "overlay/Color.hpp"

namespace Winshipping::Chests {
namespace {

std::uint32_t color(RgbColor value) { return rgbToA2R10G10B10(value); }

}

void drawChestCards(Vancar::Ui::UiDrawList& draw, const std::vector<LootChestMarker>& markers) {
    for (const LootChestMarker& marker : markers) {
        const int x = marker.x - 20;
        const int y = marker.y - 36;
        const auto accent = marker.rare ? color({80, 177, 245}) : color({233, 176, 77});
        const auto lid = marker.rare ? color({56, 112, 158}) : color({147, 90, 41});
        const auto body = marker.rare ? color({38, 73, 111}) : color({99, 58, 34});
        draw.addFilledRectangle(x + 2, y + 3, 40, 34, color({4, 8, 14}));
        draw.addRoundedRectangle(x, y, 40, 34, 5, accent);
        draw.addFilledRectangle(x + 7, y + 10, 26, 8, lid);
        draw.addFilledRectangle(x + 6, y + 16, 28, 12, body);
        draw.addFilledRectangle(x + 9, y + 10, 3, 18, accent);
        draw.addFilledRectangle(x + 28, y + 10, 3, 18, accent);
        draw.addFilledRectangle(x + 18, y + 15, 5, 8, color({248, 222, 146}));
        draw.addFilledRectangle(x + 19, y + 17, 3, 3, color({85, 63, 48}));
    }
}

}
