#include "ui/BitmapFont.hpp"

#include "ui/MenuFontData.hpp"

namespace Vancar::Ui {
namespace {

unsigned glyphIndex(char character) {
    const unsigned code = static_cast<unsigned char>(character);
    return code >= MenuFontData::First && code <= MenuFontData::Last ? code - MenuFontData::First : static_cast<unsigned>('?' - MenuFontData::First);
}

}

std::uint8_t bitmapGlyphAlpha(char character, unsigned row, unsigned column) {
    if (row >= BitmapGlyphHeight || column >= BitmapGlyphWidth) return 0;
    return MenuFontData::Pixels[(glyphIndex(character) * BitmapGlyphHeight + row) * BitmapGlyphWidth + column];
}

int bitmapGlyphAdvance(char character) { return MenuFontData::Advances[glyphIndex(character)]; }

int bitmapTextWidth(std::string_view value, unsigned scale) {
    int width = 0;
    for (char character : value) width += bitmapGlyphAdvance(character);
    return width * static_cast<int>(scale);
}

}
