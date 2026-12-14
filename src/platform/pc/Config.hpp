#pragma once

#include <cstdint>
#include <string_view>

namespace Config {

inline constexpr std::string_view TargetProcessName = "FortniteClient-Win64-Shipping.exe";
inline constexpr std::string_view QemuTarget = "win-gaming";
inline constexpr std::uint64_t ExpectedImageBase = 0x140000000;
inline constexpr std::uint64_t EprocessSectionBaseOffset = 0x2B0;

}
