#pragma once

#include <array>
#include <cstdint>

struct OverlayViewport {
    std::uint32_t width{};
    std::uint32_t height{};

    explicit operator bool() const {
        return width > 0 && height > 0 && width <= UINT16_MAX && height <= UINT16_MAX;
    }
};

struct PlayerBox {
    std::uint16_t x{};
    std::uint16_t y{};
    std::uint16_t width{};
    std::uint16_t height{};
    bool visible{true};
    bool healthBar{};
    std::uint8_t healthPercentage{100};
    bool dormant{};
    bool minimapResolved{};
    bool spikeCarrier{};
    std::uint16_t heldWeaponIcon{};
    bool synthetic{};
};

struct PlayerIcon {
    std::uint16_t x{}, y{};
    std::uint16_t id{};
    std::uint16_t width{};
    std::uint32_t color{};
};

struct PlayerLine {
    std::uint16_t x1{};
    std::uint16_t y1{};
    std::uint16_t x2{};
    std::uint16_t y2{};
    bool visible{true};
    bool outlinedWhite{};
    std::uint32_t color{};
    bool thin{};
};

struct PlayerHat {
    std::array<std::array<std::int16_t, 2>, 17> points{};
    std::uint32_t color{};
};
