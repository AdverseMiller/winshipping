#pragma once

#include <cstdint>
#include <string_view>

namespace Vancar::Ui {

constexpr int BitmapGlyphWidth = 18;
constexpr int BitmapGlyphHeight = 20;

std::uint8_t bitmapGlyphAlpha(char character, unsigned row, unsigned column);
int bitmapGlyphAdvance(char character);
int bitmapTextWidth(std::string_view text, unsigned scale = 1);

} // namespace Vancar::Ui
