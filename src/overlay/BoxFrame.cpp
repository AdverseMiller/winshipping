#include "overlay/BoxFrame.hpp"

#include "overlay/PlayerColor.hpp"

namespace Winshipping::Overlay {

ColoredBox stylePlayerBox(const Unreal::PlayerBox& box, BoxPalette palette) {
    return ColoredBox{box.x, box.y, box.width, box.height, rgbToA2R10G10B10(playerColor(box.downed, box.visible, palette.visible, palette.occluded, palette.downed))};
}

}
