#pragma once

#include "platform/InputState.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Input {

// Values from OpenOrbis include/orbis/_types/pad.h (v0.5.4).
namespace PadButton {
inline constexpr std::uint32_t Options = 0x00000008;
inline constexpr std::uint32_t Up = 0x00000010;
inline constexpr std::uint32_t Right = 0x00000020;
inline constexpr std::uint32_t Down = 0x00000040;
inline constexpr std::uint32_t Left = 0x00000080;
inline constexpr std::uint32_t L2 = 0x00000100;
inline constexpr std::uint32_t R2 = 0x00000200;
inline constexpr std::uint32_t L1 = 0x00000400;
inline constexpr std::uint32_t Triangle = 0x00001000;
inline constexpr std::uint32_t Circle = 0x00002000;
inline constexpr std::uint32_t Cross = 0x00004000;
inline constexpr std::uint32_t Square = 0x00008000;
inline constexpr std::uint32_t TouchPad = 0x00100000;
}

Platform::InputState translatePadButtons(std::uint32_t buttons);

}
