#pragma once

#include <cstdint>
#include <string_view>

namespace Vancar::Ui {

// The source artwork is the public-domain IBM 8x8 set, expanded vertically to
// the traditional 8x16 console proportions.  The extra tracking pixel keeps
// adjacent glyphs legible on high-resolution scanouts.
constexpr int BitmapGlyphWidth = 8;
constexpr int BitmapGlyphHeight = 16;
constexpr int BitmapGlyphAdvance = 9;

std::uint8_t bitmapGlyphRow(char character, unsigned row);
int bitmapTextWidth(std::string_view text, unsigned scale = 1);

} // namespace Vancar::Ui
