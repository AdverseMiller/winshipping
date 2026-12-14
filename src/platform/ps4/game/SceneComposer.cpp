#include "platform/ps4/game/SceneComposer.hpp"

#include "platform/ps4/transport/RasterFrame.hpp"

namespace Winshipping::Ps4::Game {

bool composeSceneFrame(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport, const std::vector<Unreal::PlayerBox>& players, Overlay::BoxPalette palette, const Vancar::Ui::UiDrawList* itemUi, const Vancar::Ui::UiDrawList* menuUi) {
    if (players.size() > 256) return false;
    std::vector<Overlay::ColoredBox> styled;
    styled.reserve(players.size());
    for (const auto& player : players) styled.push_back(Overlay::stylePlayerBox(player, palette));
    return Transport::buildRasterFrame(output, sequence, viewport, styled, itemUi, menuUi);
}

}
