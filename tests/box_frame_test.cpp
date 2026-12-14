#include "overlay/BoxFrame.hpp"

#include <cassert>

int main() {
    const Winshipping::Overlay::BoxPalette palette{{12, 200, 210}, {210, 25, 25}, {250, 145, 25}};
    Unreal::PlayerBox box{0x1234, 100, 200, 40, 80, true, false};
    auto styled = Winshipping::Overlay::stylePlayerBox(box, palette);
    assert(styled.x == 100 && styled.y == 200 && styled.width == 40 && styled.height == 80);
    assert(styled.color == rgbToA2R10G10B10(palette.visible));
    box.visible = false;
    styled = Winshipping::Overlay::stylePlayerBox(box, palette);
    assert(styled.color == rgbToA2R10G10B10(palette.occluded));
    box.downed = true;
    styled = Winshipping::Overlay::stylePlayerBox(box, palette);
    assert(styled.color == rgbToA2R10G10B10(palette.downed));
    box.visible = true;
    styled = Winshipping::Overlay::stylePlayerBox(box, palette);
    assert(styled.color == rgbToA2R10G10B10(palette.downed));
}
