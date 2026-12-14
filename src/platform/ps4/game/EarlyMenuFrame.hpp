#pragma once

#include "overlay/OverlayPrimitives.hpp"

#include <cstdint>
#include <vector>

namespace Winshipping::Ps4::Game {

inline constexpr OverlayViewport EarlyMenuViewport{1920u, 1080u};
inline constexpr std::uint32_t EarlyMenuBurstFrames = 8u;

// Builds a first-frame raster from the shared menu without reading UWorld.
// A title-start callback can stage it before VideoOut registers its buffers.
// This only prepares pixels; it does not install hooks or submit GPU work.
bool buildEarlyMenuFrame(std::vector<std::uint8_t>& output, std::uint64_t sequence, OverlayViewport viewport);

}
