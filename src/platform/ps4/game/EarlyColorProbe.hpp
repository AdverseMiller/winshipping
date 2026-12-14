#pragma once

#include "overlay/OverlayPrimitives.hpp"

#include <cstdint>
#include <vector>

namespace Winshipping::Ps4::Game {

// Diagnostic-only 64x64 RGBA rectangle. This stages pixels without touching the display or GPU.
bool buildEarlyColorProbe(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport);

}
