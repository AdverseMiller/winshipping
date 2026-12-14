#include "chests/PossibleSiteOverlay.hpp"

#include "Unreal.hpp"
#include "overlay/Color.hpp"
#include "ui/BitmapFont.hpp"
#include "ui/UiDrawList.hpp"

#include <algorithm>
#include <string_view>
#include <vector>

namespace Winshipping::Chests {

std::size_t drawPossibleSites(Vancar::Ui::UiDrawList& drawList, ProcessMemory& memory, const Unreal::ActorSnapshot& snapshot, const std::vector<PossibleSite>& sites, std::uint16_t screenWidth, std::uint16_t screenHeight) {
    if (sites.empty() || !screenWidth || !screenHeight) return 0;
    std::vector<Unreal::LlamaPosition> positions;
    positions.reserve(sites.size());
    for (const auto& site : sites) positions.push_back(Unreal::LlamaPosition{site.actor, site.x, site.y, site.z + 75.0});
    const auto markers = Unreal::projectLlamaMarkers(memory, snapshot, positions, screenWidth, screenHeight);
    const auto amber = rgbToA2R10G10B10({245, 186, 80});
    const auto dark = rgbToA2R10G10B10({24, 26, 30});
    constexpr std::string_view label = "POSSIBLE SITE";
    const int labelWidth = Vancar::Ui::bitmapTextWidth(label);
    const int panelWidth = labelWidth + 16;
    const std::size_t count = std::min<std::size_t>(markers.size(), 128);
    for (std::size_t index = 0; index < count; ++index) {
        const auto& marker = markers[index];
        drawList.addCircle(marker.x, marker.y, 10, 2, amber);
        drawList.addLine(marker.x - 4, marker.y, marker.x + 4, marker.y, 1, amber);
        drawList.addLine(marker.x, marker.y - 4, marker.x, marker.y + 4, 1, amber);
        drawList.addRoundedRectangle(marker.x - panelWidth / 2, marker.y - 40, panelWidth, 24, 5, dark);
        drawList.addText(marker.x - labelWidth / 2, marker.y - 38, labelWidth, 20, label, amber, 0, dark);
    }
    return count;
}

}
