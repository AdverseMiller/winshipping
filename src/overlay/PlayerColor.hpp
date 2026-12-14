#pragma once

#include "overlay/Color.hpp"

namespace Winshipping::Overlay {

inline RgbColor playerColor(bool downed, bool visible, RgbColor visibleColor, RgbColor occludedColor, RgbColor downedColor) {
    if (downed) return downedColor;
    return visible ? visibleColor : occludedColor;
}

}
