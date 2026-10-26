#include "ui/ControlMenu.hpp"

#include "overlay/Color.hpp"
#include "ui/BitmapFont.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

namespace Winshipping::Ui {
namespace {

constexpr std::uint8_t VkLeftButton = 0x01;
constexpr std::uint8_t VkTab = 0x09;
constexpr std::uint8_t VkEnter = 0x0D;
constexpr std::uint8_t VkHome = 0x24;
constexpr std::uint8_t VkLeft = 0x25;
constexpr std::uint8_t VkUp = 0x26;
constexpr std::uint8_t VkRight = 0x27;
constexpr std::uint8_t VkDown = 0x28;
constexpr std::uint8_t VkLeftShift = 0xA0;
constexpr std::uint8_t VkRightShift = 0xA1;
constexpr std::array<std::string_view, 12> WeaponLabels{"Unknown weapon", "Pistol", "Shotgun", "Rifle", "SMG", "Sniper", "Launcher", "Bow", "Minigun", "Melee", "Utility", "Unarmed"};
constexpr std::array<std::string_view, 9> RarityLabels{"OFF", "COMMON", "UNCOMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC", "TRANSCENDENT", "UNATTAINABLE"};

std::uint32_t color(std::uint8_t red, std::uint8_t green, std::uint8_t blue) { return rgbToA2R10G10B10({red, green, blue}); }

std::string number(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f", value);
    return buffer;
}

std::string preciseNumber(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.3f", value);
    return buffer;
}

template <typename T>
bool set(T& effective, T& persistent, const T& value) { return applyMenuSetting(effective, persistent, value); }

}

unsigned ControlMenu::rowCount() const {
    switch (tab_) {
        case Tab::Aim: return 11;
        case Tab::Weapons: return 13;
        case Tab::Visuals: return 10;
        case Tab::Misc: return 4;
        case Tab::Count: break;
    }
    return 1;
}

bool ControlMenu::edge(const MenuInputState& input, std::uint8_t key) const { return input.isDown(key) && !previous_.isDown(key); }

bool ControlMenu::repeated(const MenuInputState& input, std::uint8_t key, std::chrono::steady_clock::time_point now) {
    if (!input.isDown(key)) {
        repeatAt_[key] = {};
        return false;
    }
    if (!previous_.isDown(key)) {
        repeatAt_[key] = now + std::chrono::milliseconds(350);
        return true;
    }
    if (repeatAt_[key] != std::chrono::steady_clock::time_point{} && now >= repeatAt_[key]) {
        repeatAt_[key] = now + std::chrono::milliseconds(70);
        return true;
    }
    return false;
}

bool ControlMenu::sliderRow(unsigned row) const {
    if (tab_ == Tab::Aim) return row == 3 || row == 4 || row == 6;
    if (tab_ == Tab::Weapons) return row >= 1 && row <= 12;
    return tab_ == Tab::Visuals && row >= 4 && row <= 9;
}

bool ControlMenu::optionalSliderRow(unsigned row) const { return (tab_ == Tab::Aim && row == 6) || tab_ == Tab::Weapons; }

bool ControlMenu::changeValue(int direction, bool activate, MenuSettings& effective, MenuSettings& persistent) {
    if (focus_ == 0) return false;
    const auto toggle = [direction](bool& live, bool& saved) { return set(live, saved, direction < 0 ? false : direction > 0 ? true : !live); };
    const auto adjust = [direction](double value) { return std::clamp(std::round((value + direction * 0.5) * 2.0) / 2.0, 1.0, 100.0); };
    if (tab_ == Tab::Aim) {
        switch (focus_) {
            case 1: return toggle(effective.aimEnabled, persistent.aimEnabled);
            case 2: return set(effective.aimOutputMode, persistent.aimOutputMode, direction < 0 ? AimOutputMode::Memory : direction > 0 ? AimOutputMode::Mouse : effective.aimOutputMode == AimOutputMode::Memory ? AimOutputMode::Mouse : AimOutputMode::Memory);
            case 3: return direction != 0 && set(effective.smoothing, persistent.smoothing, adjust(effective.smoothing));
            case 4: return direction != 0 && set(effective.mouseDegreesPerCount, persistent.mouseDegreesPerCount, std::clamp(std::round((effective.mouseDegreesPerCount + direction * 0.005) * 1000.0) / 1000.0, 0.001, 0.2));
            case 5: return set(effective.vehicleSmoothing, persistent.vehicleSmoothing, direction < 0 ? std::optional<double>{} : direction > 0 ? std::optional<double>{effective.vehicleSmoothing.value_or(effective.smoothing)} : effective.vehicleSmoothing ? std::optional<double>{} : std::optional<double>{effective.smoothing});
            case 6: return direction != 0 && set(effective.vehicleSmoothing, persistent.vehicleSmoothing, std::optional<double>{adjust(effective.vehicleSmoothing.value_or(effective.smoothing))});
            case 7: return toggle(effective.llamaAimEnabled, persistent.llamaAimEnabled);
            case 8: return toggle(effective.groundItemAimEnabled, persistent.groundItemAimEnabled);
            case 9: {
                const int current = effective.rarity ? static_cast<int>(*effective.rarity) + 1 : 0;
                const int next = (current + (direction < 0 ? -1 : 1) + static_cast<int>(RarityLabels.size())) % static_cast<int>(RarityLabels.size());
                const std::optional<Unreal::ItemRarity> value = next == 0 ? std::nullopt : std::optional<Unreal::ItemRarity>{static_cast<Unreal::ItemRarity>(next - 1)};
                return set(effective.rarity, persistent.rarity, value);
            }
            default: return false;
        }
    }
    if (tab_ == Tab::Weapons && focus_ <= WeaponLabels.size()) {
        auto& live = effective.weaponSmoothing[focus_ - 1];
        auto& saved = persistent.weaponSmoothing[focus_ - 1];
        if (activate && direction == 0) return set(live, saved, live ? std::optional<double>{} : std::optional<double>{effective.smoothing});
        return direction != 0 && set(live, saved, std::optional<double>{adjust(live.value_or(effective.smoothing))});
    }
    if (tab_ == Tab::Visuals) {
        if (focus_ == 1) {
            const bool next = direction < 0 ? false : direction > 0 ? true : !effective.boxes;
            const bool changed = set(effective.boxes, persistent.boxes, next);
            return next ? set(effective.chams, persistent.chams, false) || changed : changed;
        }
        if (focus_ == 2) {
            const bool next = direction < 0 ? false : direction > 0 ? true : !effective.chams;
            const bool changed = set(effective.chams, persistent.chams, next);
            return next ? set(effective.boxes, persistent.boxes, false) || changed : changed;
        }
        if (focus_ == 3) return toggle(effective.ignoreIsABot, persistent.ignoreIsABot);
        if (focus_ >= 4 && focus_ <= 9 && direction != 0) {
            RgbColor value = focus_ <= 6 ? effective.visibleColor : effective.occludedColor;
            std::uint8_t* channel = (focus_ - 4) % 3 == 0 ? &value.red : (focus_ - 4) % 3 == 1 ? &value.green : &value.blue;
            *channel = static_cast<std::uint8_t>(std::clamp(static_cast<int>(*channel) + direction * 5, 0, 255));
            if (focus_ <= 6) return set(effective.visibleColor, persistent.visibleColor, value);
            return set(effective.occludedColor, persistent.occludedColor, value);
        }
    }
    if (tab_ == Tab::Misc) {
        if (focus_ == 1) return toggle(effective.ignoreTeams, persistent.ignoreTeams);
        if (focus_ == 2) return toggle(effective.debug, persistent.debug);
        if (focus_ == 3) return toggle(effective.printActors, persistent.printActors);
    }
    return false;
}

bool ControlMenu::sliderValue(unsigned row, int pointerX, MenuSettings& effective, MenuSettings& persistent) {
    if (row >= controlBounds_.size() || !sliderRow(row)) return false;
    const Rect control = controlBounds_[row];
    if (control.width <= 0) return false;
    const int sliderStart = control.x + (optionalSliderRow(row) ? 32 : 0);
    const int sliderWidth = control.width - (optionalSliderRow(row) ? 32 : 0);
    const double fraction = std::clamp(static_cast<double>(pointerX - sliderStart) / sliderWidth, 0.0, 1.0);
    if (tab_ == Tab::Aim && row == 3) return set(effective.smoothing, persistent.smoothing, std::round((1.0 + fraction * 99.0) * 2.0) / 2.0);
    if (tab_ == Tab::Aim && row == 4) return set(effective.mouseDegreesPerCount, persistent.mouseDegreesPerCount, std::round((0.001 + fraction * 0.199) * 1000.0) / 1000.0);
    if (tab_ == Tab::Aim && row == 6) return set(effective.vehicleSmoothing, persistent.vehicleSmoothing, std::optional<double>{std::round((1.0 + fraction * 99.0) * 2.0) / 2.0});
    if (tab_ == Tab::Weapons) return set(effective.weaponSmoothing[row - 1], persistent.weaponSmoothing[row - 1], std::optional<double>{std::round((1.0 + fraction * 99.0) * 2.0) / 2.0});
    if (tab_ == Tab::Visuals) {
        RgbColor value = row <= 6 ? effective.visibleColor : effective.occludedColor;
        std::uint8_t* channel = (row - 4) % 3 == 0 ? &value.red : (row - 4) % 3 == 1 ? &value.green : &value.blue;
        *channel = static_cast<std::uint8_t>(std::lround(fraction * 255.0));
        if (row <= 6) return set(effective.visibleColor, persistent.visibleColor, value);
        return set(effective.occludedColor, persistent.occludedColor, value);
    }
    return false;
}

bool ControlMenu::navigate(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged) {
    bool changed = false;
    valueChanged = false;
    if (!input.isDown(VkLeftButton)) pointerDragRow_.reset();
    if (input.pointerAvailable && edge(input, VkLeftButton)) {
        for (unsigned index = 0; index < tabBounds_.size(); ++index) {
            if (!tabBounds_[index].contains(input.pointerX, input.pointerY)) continue;
            const Tab chosen = static_cast<Tab>(index);
            changed = tab_ != chosen || focus_ != 0;
            tab_ = chosen;
            focus_ = 0;
            return changed;
        }
        for (unsigned row = 1; row < rowCount(); ++row) {
            if (!rowBounds_[row].contains(input.pointerX, input.pointerY)) continue;
            changed = focus_ != row;
            focus_ = row;
            if (controlBounds_[row].contains(input.pointerX, input.pointerY)) {
                if (optionalSliderRow(row) && input.pointerX < controlBounds_[row].x + 32) valueChanged = changeValue(0, true, effective, persistent);
                else if (sliderRow(row)) {
                    pointerDragRow_ = row;
                    valueChanged = sliderValue(row, input.pointerX, effective, persistent);
                } else valueChanged = changeValue(0, true, effective, persistent);
            }
            return changed || valueChanged;
        }
    }
    if (input.pointerAvailable && input.isDown(VkLeftButton) && pointerDragRow_ && controlBounds_[*pointerDragRow_].contains(input.pointerX, input.pointerY)) valueChanged = sliderValue(*pointerDragRow_, input.pointerX, effective, persistent);
    if (edge(input, VkHome)) {
        focus_ = 0;
        changed = true;
    } else if (edge(input, VkUp) || (edge(input, VkTab) && input.isDown(VkLeftShift))) {
        focus_ = focus_ == 0 ? rowCount() - 1 : focus_ - 1;
        changed = true;
    } else if (edge(input, VkDown) || edge(input, VkTab)) {
        focus_ = (focus_ + 1) % rowCount();
        changed = true;
    }
    int direction{};
    if (repeated(input, VkLeft, now)) direction = -1;
    else if (repeated(input, VkRight, now)) direction = 1;
    if (direction || edge(input, VkEnter)) {
        if (focus_ == 0) {
            const int count = static_cast<int>(Tab::Count);
            tab_ = static_cast<Tab>((static_cast<int>(tab_) + (direction < 0 ? -1 : 1) + count) % count);
            return true;
        }
        valueChanged |= changeValue(direction, edge(input, VkEnter), effective, persistent);
        changed |= valueChanged;
    }
    return changed;
}

void ControlMenu::drawText(Rect rect, std::string_view value, std::uint32_t foreground, bool centered) {
    if (rect.width <= 0 || rect.height <= 0 || value.empty()) return;
    const int width = std::min(rect.width, Vancar::Ui::bitmapTextWidth(value));
    if (centered) rect.x += std::max(0, (rect.width - width) / 2);
    frame_.addText(rect.x, rect.y, width, rect.height, value, foreground);
}

void ControlMenu::drawRow(unsigned index, std::string_view label, std::string_view value, bool selected, bool enabled, bool slider, double fraction) {
    const Rect row{panelX_ + 12, panelY_ + 102 + static_cast<int>(index - 1) * rowHeight_, panelWidth_ - 24, rowHeight_};
    rowBounds_[index] = row;
    frame_.addFilledRectangle(row.x, row.y, row.width, row.height, selected ? color(25, 39, 49) : index % 2 ? color(17, 22, 29) : color(19, 24, 31));
    if (selected) {
        frame_.addFilledRectangle(row.x, row.y, 4, row.height, color(59, 226, 229));
        frame_.addRectangle(row.x, row.y, row.width, row.height, 1, color(45, 88, 96));
    }
    const Rect control{row.x + row.width - 225, row.y + 4, 218, std::max(1, row.height - 8)};
    controlBounds_[index] = control;
    drawText({row.x + 14, row.y + 4, control.x - row.x - 22, row.height - 4}, label, color(218, 225, 232));
    frame_.addFilledRectangle(control.x, control.y, control.width, control.height, enabled ? color(24, 84, 67) : color(42, 47, 55));
    frame_.addRectangle(control.x, control.y, control.width, control.height, 1, selected ? color(59, 226, 229) : color(81, 90, 101));
    if (optionalSliderRow(index)) {
        frame_.addFilledRectangle(control.x + 7, control.y + 4, 16, std::max(1, control.height - 8), enabled ? color(51, 208, 143) : color(22, 26, 32));
        frame_.addRectangle(control.x + 7, control.y + 4, 16, std::max(1, control.height - 8), 1, enabled ? color(174, 255, 218) : color(105, 115, 126));
    }
    if (slider) {
        const int start = control.x + (optionalSliderRow(index) ? 32 : 0);
        const int width = control.width - (optionalSliderRow(index) ? 32 : 0);
        const int filled = static_cast<int>(std::lround(std::clamp(fraction, 0.0, 1.0) * width));
        if (filled > 0) frame_.addFilledRectangle(start + 1, control.y + control.height - 4, std::max(0, filled - 2), 3, color(59, 226, 229));
    }
    drawText({control.x + 6, control.y + 2, control.width - 12, control.height - 2}, value, color(235, 241, 245), true);
}

void ControlMenu::build(OverlayViewport viewport, const MenuSettings& settings) {
    frame_.clear();
    rowBounds_.fill({});
    controlBounds_.fill({});
    tabBounds_.fill({});
    if (!viewport) return;
    panelWidth_ = std::min(660, static_cast<int>(viewport.width) - 32);
    panelHeight_ = std::min(560, static_cast<int>(viewport.height) - 32);
    panelX_ = std::max(0, (static_cast<int>(viewport.width) - panelWidth_) / 2);
    panelY_ = std::max(0, (static_cast<int>(viewport.height) - panelHeight_) / 2);
    rowHeight_ = std::clamp((panelHeight_ - 155) / static_cast<int>(rowCount() - 1), 21, 29);
    frame_.addScissor(0, 0, static_cast<int>(viewport.width), static_cast<int>(viewport.height));
    frame_.addFilledRectangle(panelX_, panelY_, panelWidth_, panelHeight_, color(14, 18, 24));
    frame_.addRectangle(panelX_, panelY_, panelWidth_, panelHeight_, 2, color(4, 8, 12));
    frame_.addFilledRectangle(panelX_ + 2, panelY_ + 2, panelWidth_ - 4, 38, color(23, 30, 39));
    drawText({panelX_ + 16, panelY_ + 11, panelWidth_ - 32, 25}, "WINSHIPPING  //  CONTROL PANEL", color(59, 226, 229));
    constexpr std::array<std::string_view, 4> labels{"AIM", "WEAPONS", "VISUALS", "MISC"};
    const int tabGap = 5;
    const int tabWidth = (panelWidth_ - 24 - tabGap * 5) / 4;
    for (unsigned index = 0; index < labels.size(); ++index) {
        const Rect tab{panelX_ + 12 + tabGap + static_cast<int>(index) * (tabWidth + tabGap), panelY_ + 54, tabWidth, 36};
        tabBounds_[index] = tab;
        const bool active = static_cast<unsigned>(tab_) == index;
        frame_.addFilledRectangle(tab.x, tab.y, tab.width, tab.height, active ? color(30, 78, 84) : color(25, 31, 39));
        frame_.addRectangle(tab.x, tab.y, tab.width, tab.height, 1, active ? color(59, 226, 229) : color(57, 66, 77));
        if (active) frame_.addFilledRectangle(tab.x + 1, tab.y + tab.height - 3, tab.width - 2, 2, color(59, 226, 229));
        drawText(tab, labels[index], active ? color(244, 252, 252) : color(163, 174, 185), true);
    }
    if (tab_ == Tab::Aim) {
        drawRow(1, "Aim assist (RMB)", settings.aimEnabled ? "ON" : "OFF", focus_ == 1, settings.aimEnabled);
        drawRow(2, "Aim output", settings.aimOutputMode == AimOutputMode::Memory ? "MEMORY" : "MOUSE", focus_ == 2, settings.aimOutputMode == AimOutputMode::Mouse);
        drawRow(3, "Smoothing", number(settings.smoothing), focus_ == 3, true, true, (settings.smoothing - 1.0) / 99.0);
        drawRow(4, "Mouse deg/count", preciseNumber(settings.mouseDegreesPerCount), focus_ == 4, settings.aimOutputMode == AimOutputMode::Mouse, true, (settings.mouseDegreesPerCount - 0.001) / 0.199);
        drawRow(5, "Vehicle override", settings.vehicleSmoothing ? "ON" : "OFF", focus_ == 5, settings.vehicleSmoothing.has_value());
        drawRow(6, "Vehicle smoothing", settings.vehicleSmoothing ? number(*settings.vehicleSmoothing) : "OFF", focus_ == 6, settings.vehicleSmoothing.has_value(), true, (settings.vehicleSmoothing.value_or(1.0) - 1.0) / 99.0);
        drawRow(7, "Llama target (U)", settings.llamaAimEnabled ? "ON" : "OFF", focus_ == 7, settings.llamaAimEnabled);
        drawRow(8, "Ground item target (Y)", settings.groundItemAimEnabled ? "ON" : "OFF", focus_ == 8, settings.groundItemAimEnabled);
        const unsigned rarity = settings.rarity ? static_cast<unsigned>(*settings.rarity) + 1 : 0;
        drawRow(9, "Minimum item rarity", RarityLabels[std::min<std::size_t>(rarity, RarityLabels.size() - 1)], focus_ == 9, settings.rarity.has_value());
        drawRow(10, "Item filter (--item-name)", settings.itemName.empty() ? "NOT SET" : settings.itemName, focus_ == 10, !settings.itemName.empty());
    } else if (tab_ == Tab::Weapons) {
        for (unsigned row = 1; row <= WeaponLabels.size(); ++row) {
            const auto& value = settings.weaponSmoothing[row - 1];
            drawRow(row, std::string(WeaponLabels[row - 1]) + " smoothing", value ? number(*value) : "OFF", focus_ == row, value.has_value(), true, (value.value_or(1.0) - 1.0) / 99.0);
        }
    } else if (tab_ == Tab::Visuals) {
        drawRow(1, "Player boxes", settings.boxes ? "ON" : "OFF", focus_ == 1, settings.boxes);
        drawRow(2, "Chams", settings.chams ? "ON" : "OFF", focus_ == 2, settings.chams);
        drawRow(3, "Include bots", settings.ignoreIsABot ? "ON" : "OFF", focus_ == 3, settings.ignoreIsABot);
        for (unsigned row = 4; row <= 9; ++row) {
            const RgbColor value = row <= 6 ? settings.visibleColor : settings.occludedColor;
            const unsigned component = (row - 4) % 3;
            const std::uint8_t channel = component == 0 ? value.red : component == 1 ? value.green : value.blue;
            const std::string label = std::string(row <= 6 ? "Visible box / " : "Occluded box / ") + std::string(component == 0 ? "Red" : component == 1 ? "Green" : "Blue");
            drawRow(row, label, std::to_string(channel), focus_ == row, true, true, static_cast<double>(channel) / 255.0);
        }
    } else if (tab_ == Tab::Misc) {
        drawRow(1, "Ignore teams", settings.ignoreTeams ? "ON" : "OFF", focus_ == 1, settings.ignoreTeams);
        drawRow(2, "Debug console", settings.debug ? "ON" : "OFF", focus_ == 2, settings.debug);
        drawRow(3, "Print all actors", settings.printActors ? "ON" : "OFF", focus_ == 3, settings.printActors);
    }
    const int footerY = panelY_ + panelHeight_ - 29;
    frame_.addLine(panelX_ + 12, footerY - 4, panelX_ + panelWidth_ - 12, footerY - 4, 1, color(48, 59, 70));
    drawText({panelX_ + 12, footerY, panelWidth_ - 24, 22}, "MOUSE OR TAB / ARROWS    LEFT / RIGHT CHANGE    RSHIFT CLOSE", color(132, 146, 158), true);
}

bool ControlMenu::update(const MenuInputState& input, OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, const PersistCallback& persist) {
    const bool shift = input.isDown(VkRightShift);
    const bool visibilityChanged = shift && !previousShift_;
    if (visibilityChanged) {
        visible_ = !visible_;
        forceBuild_ = true;
        pointerDragRow_.reset();
        if (!visible_) frame_.clear();
    }
    previousShift_ = shift;
    bool navigationChanged{};
    bool valueChanged{};
    if (visible_) {
        navigationChanged = navigate(input, now, effective, persistent, valueChanged);
        if (valueChanged && persist) persist();
        if (forceBuild_ || navigationChanged || now >= nextBuild_) {
            build(viewport, effective);
            nextBuild_ = now + std::chrono::milliseconds(16);
            forceBuild_ = false;
        }
    }
    previous_ = input;
    return visibilityChanged || navigationChanged || valueChanged;
}

}
