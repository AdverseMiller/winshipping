#pragma once

#include <string_view>

namespace Winshipping::Ui::ControllerTextEntry {

inline constexpr std::string_view KeywordCharacters = "abcdefghijklmnopqrstuvwxyz0123456789 -";

inline unsigned move(unsigned index, int displacement, std::string_view characters) {
    const int count = static_cast<int>(characters.size());
    return count ? static_cast<unsigned>((static_cast<int>(index) + displacement % count + count) % count) : 0;
}

}
