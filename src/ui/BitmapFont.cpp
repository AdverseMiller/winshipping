#include "ui/BitmapFont.hpp"

// Public-domain IBM-derived basic Latin bitmap data by Daniel Hepper.
#include "font8x8_basic.h"

namespace Vancar::Ui {

std::uint8_t bitmapGlyphRow(char character, unsigned row) {
    if (row >= BitmapGlyphHeight)
        return 0;
    const auto code = static_cast<unsigned char>(character);
    const unsigned printable = code >= 32 && code <= 126 ? code : static_cast<unsigned>('?');
    return static_cast<std::uint8_t>(font8x8_basic[printable][row / 2]);
}

int bitmapTextWidth(std::string_view text, unsigned scale) {
    return static_cast<int>(text.size() * BitmapGlyphAdvance * scale);
}

} // namespace Vancar::Ui
