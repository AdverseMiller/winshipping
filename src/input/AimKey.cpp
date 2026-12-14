#include "input/AimKey.hpp"

#include <charconv>
#include <cstdio>

namespace Winshipping::Input {

bool validAimKey(std::uint8_t key) { return key != 0 && key != 0x1B && key != 0xA1; }

std::optional<std::uint8_t> parseAimKey(std::string_view value) {
    int base = 10;
    if (value.size() > 2 && value.substr(0, 2) == "0x") {
        value.remove_prefix(2);
        base = 16;
    }
    unsigned parsed{};
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed, base);
    if (value.empty() || result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed > 255 || !validAimKey(static_cast<std::uint8_t>(parsed))) return std::nullopt;
    return static_cast<std::uint8_t>(parsed);
}

std::string aimKeyName(std::uint8_t key) {
    if (key >= '0' && key <= '9') return std::string(1, static_cast<char>(key));
    if (key >= 'A' && key <= 'Z') return std::string(1, static_cast<char>(key));
    if (key >= 0x70 && key <= 0x87) return "F" + std::to_string(key - 0x70 + 1);
    switch (key) {
        case 0x01: return "Left Mouse";
        case 0x02: return "Right Mouse";
        case 0x04: return "Middle Mouse";
        case 0x05: return "Mouse 4";
        case 0x06: return "Mouse 5";
        case 0x08: return "Backspace";
        case 0x09: return "Tab";
        case 0x0D: return "Enter";
        case 0x10: return "Shift";
        case 0x11: return "Ctrl";
        case 0x12: return "Alt";
        case 0x20: return "Space";
        case 0x21: return "Page Up";
        case 0x22: return "Page Down";
        case 0x23: return "End";
        case 0x24: return "Home";
        case 0x25: return "Left";
        case 0x26: return "Up";
        case 0x27: return "Right";
        case 0x28: return "Down";
        case 0x2D: return "Insert";
        case 0x2E: return "Delete";
        case 0xA0: return "Left Shift";
        case 0xA2: return "Left Ctrl";
        case 0xA3: return "Right Ctrl";
        case 0xA4: return "Left Alt";
        case 0xA5: return "Right Alt";
        default: break;
    }
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "VK 0x%02X", key);
    return buffer;
}

std::string aimKeySetting(std::uint8_t key) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "0x%02X", key);
    return buffer;
}

}
