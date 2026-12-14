#pragma once

#include <array>
#include <cstdint>

namespace Winshipping::Platform {

// Backends translate their native buttons into this shared menu key space.
struct InputState {
    std::array<std::uint8_t, 256> down{};
    std::int32_t pointerX{};
    std::int32_t pointerY{};
    bool pointerAvailable{};
    bool controllerText{};

    bool isDown(std::uint8_t key) const { return down[key] != 0; }
};

namespace Key {

inline constexpr std::uint8_t Confirm = 0x0D;
inline constexpr std::uint8_t Cancel = 0x1B;
inline constexpr std::uint8_t Menu = 0xA1;
inline constexpr std::uint8_t Left = 0x25;
inline constexpr std::uint8_t Up = 0x26;
inline constexpr std::uint8_t Right = 0x27;
inline constexpr std::uint8_t Down = 0x28;
inline constexpr std::uint8_t Category = 0x09;

}

}
