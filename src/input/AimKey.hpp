#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Winshipping::Input {

bool validAimKey(std::uint8_t key);
std::optional<std::uint8_t> parseAimKey(std::string_view value);
std::string aimKeyName(std::uint8_t key);
std::string aimKeySetting(std::uint8_t key);

}
