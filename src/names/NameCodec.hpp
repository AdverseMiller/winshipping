#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace Winshipping::Names {

std::uint32_t decodeIndex(std::uint32_t encoded);
std::string decodeBytes(std::string_view encoded);

}
