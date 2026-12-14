#include "ui/ColorPicker.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace Winshipping::Ui {
namespace {

constexpr std::array<RgbColor, 12> Presets{{{59, 226, 229}, {0, 255, 0}, {255, 65, 85}, {255, 198, 63}, {154, 111, 255}, {255, 106, 191}, {70, 146, 255}, {255, 255, 255}, {0, 0, 0}, {255, 128, 0}, {106, 222, 157}, {128, 128, 128}}};

std::uint32_t packed(RgbColor color) { return rgbToA2R10G10B10(color); }

std::string hex(RgbColor color) {
    char buffer[8]{};
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X", color.red, color.green, color.blue);
    return buffer;
}

}

HsvColor rgbToHsv(RgbColor color) {
    const double red = color.red / 255.0;
    const double green = color.green / 255.0;
    const double blue = color.blue / 255.0;
    const double maximum = std::max({red, green, blue});
    const double minimum = std::min({red, green, blue});
    const double delta = maximum - minimum;
    HsvColor hsv{};
    hsv.value = maximum;
    hsv.saturation = maximum == 0.0 ? 0.0 : delta / maximum;
    if (delta == 0.0) return hsv;
    if (maximum == red) hsv.hue = 60.0 * std::fmod((green - blue) / delta + 6.0, 6.0);
    else if (maximum == green) hsv.hue = 60.0 * ((blue - red) / delta + 2.0);
    else hsv.hue = 60.0 * ((red - green) / delta + 4.0);
    return hsv;
}

RgbColor hsvToRgb(HsvColor color) {
    const double hue = std::fmod(std::fmod(color.hue, 360.0) + 360.0, 360.0);
    const double saturation = std::clamp(color.saturation, 0.0, 1.0);
    const double value = std::clamp(color.value, 0.0, 1.0);
    const double chroma = value * saturation;
    const double secondary = chroma * (1.0 - std::abs(std::fmod(hue / 60.0, 2.0) - 1.0));
    const double offset = value - chroma;
    double red = 0.0, green = 0.0, blue = 0.0;
    if (hue < 60.0) { red = chroma; green = secondary; }
    else if (hue < 120.0) { red = secondary; green = chroma; }
    else if (hue < 180.0) { green = chroma; blue = secondary; }
    else if (hue < 240.0) { green = secondary; blue = chroma; }
    else if (hue < 300.0) { red = secondary; blue = chroma; }
    else { red = chroma; blue = secondary; }
    return RgbColor{static_cast<std::uint8_t>(std::lround((red + offset) * 255.0)), static_cast<std::uint8_t>(std::lround((green + offset) * 255.0)), static_cast<std::uint8_t>(std::lround((blue + offset) * 255.0))};
}

void ColorPicker::layout(int x, int y, int width, int height) {
    panel_ = {x, y, width, height};
    const int paletteHeight = std::max(32, height - 40);
    const int paletteWidth = std::min(218, std::max(96, width / 3));
    palette_ = {x + 14, y + 31, paletteWidth, paletteHeight - 28};
    hueBar_ = {palette_.x + palette_.width + 12, palette_.y, 24, palette_.height};
    presets_ = {hueBar_.x + hueBar_.width + 22, palette_.y + 69, std::max(1, x + width - hueBar_.x - hueBar_.width - 36), 70};
}

void ColorPicker::open(RgbColor color) { hue_ = rgbToHsv(color).hue; }

RgbColor ColorPicker::stepPreset(RgbColor current, int direction) {
    std::size_t nearest = 0;
    int nearestDistance = 3 * 255 * 255 + 1;
    for (std::size_t index = 0; index < Presets.size(); ++index) {
        const int red = static_cast<int>(current.red) - Presets[index].red;
        const int green = static_cast<int>(current.green) - Presets[index].green;
        const int blue = static_cast<int>(current.blue) - Presets[index].blue;
        const int distance = red * red + green * green + blue * blue;
        if (distance >= nearestDistance) continue;
        nearest = index;
        nearestDistance = distance;
    }
    const std::size_t next = direction < 0 ? (nearest + Presets.size() - 1) % Presets.size() : (nearest + 1) % Presets.size();
    return Presets[next];
}

RgbColor ColorPicker::adjust(RgbColor current, int hueSteps, int saturationSteps, int valueSteps) {
    HsvColor hsv = rgbToHsv(current);
    if (hueSteps) hue_ = std::fmod(std::fmod(hue_ + hueSteps * 5.0, 360.0) + 360.0, 360.0);
    hsv.hue = hue_;
    hsv.saturation = std::clamp(hsv.saturation + saturationSteps * 0.05, 0.0, 1.0);
    hsv.value = std::clamp(hsv.value + valueSteps * 0.05, 0.0, 1.0);
    return hsvToRgb(hsv);
}

bool ColorPicker::contains(int x, int y) const { return panel_.contains(x, y); }

std::optional<RgbColor> ColorPicker::pick(int x, int y, RgbColor current) {
    const HsvColor previous = rgbToHsv(current);
    if (palette_.contains(x, y)) return hsvToRgb({hue_, std::clamp(static_cast<double>(x - palette_.x) / std::max(1, palette_.width - 1), 0.0, 1.0), std::clamp(1.0 - static_cast<double>(y - palette_.y) / std::max(1, palette_.height - 1), 0.0, 1.0)});
    if (hueBar_.contains(x, y)) {
        hue_ = std::clamp(static_cast<double>(y - hueBar_.y) / std::max(1, hueBar_.height - 1), 0.0, 1.0) * 359.0;
        return hsvToRgb({hue_, previous.saturation, previous.value});
    }
    if (presets_.contains(x, y)) {
        const int columnWidth = std::max(1, presets_.width / 6);
        const int rowHeight = std::max(1, presets_.height / 2);
        const int column = std::clamp((x - presets_.x) / columnWidth, 0, 5);
        const int row = std::clamp((y - presets_.y) / rowHeight, 0, 1);
        const RgbColor preset = Presets[static_cast<std::size_t>(row * 6 + column)];
        hue_ = rgbToHsv(preset).hue;
        return preset;
    }
    return std::nullopt;
}

void ColorPicker::draw(Vancar::Ui::UiDrawList& frame, RgbColor selected, std::string_view title) const {
    frame.addFilledRectangle(panel_.x, panel_.y, panel_.width, panel_.height, packed({20, 27, 35}));
    frame.addRectangle(panel_.x, panel_.y, panel_.width, panel_.height, 1, packed({59, 76, 88}));
    frame.addText(panel_.x + 14, panel_.y + 7, panel_.width - 28, 18, title, packed({222, 234, 242}), 0, packed({20, 27, 35}));
    constexpr int Columns = 36;
    constexpr int Rows = 24;
    for (int row = 0; row < Rows; ++row) {
        const int top = palette_.y + row * palette_.height / Rows;
        const int bottom = palette_.y + (row + 1) * palette_.height / Rows;
        for (int column = 0; column < Columns; ++column) {
            const int left = palette_.x + column * palette_.width / Columns;
            const int right = palette_.x + (column + 1) * palette_.width / Columns;
            const RgbColor sample = hsvToRgb({hue_, (column + 0.5) / Columns, 1.0 - (row + 0.5) / Rows});
            frame.addFilledRectangle(left, top, right - left, bottom - top, packed(sample));
        }
    }
    frame.addRectangle(palette_.x - 1, palette_.y - 1, palette_.width + 2, palette_.height + 2, 1, packed({119, 134, 148}));
    for (int step = 0; step < 48; ++step) {
        const int top = hueBar_.y + step * hueBar_.height / 48;
        const int bottom = hueBar_.y + (step + 1) * hueBar_.height / 48;
        frame.addFilledRectangle(hueBar_.x, top, hueBar_.width, bottom - top, packed(hsvToRgb({step * 360.0 / 48, 1.0, 1.0})));
    }
    frame.addRectangle(hueBar_.x - 1, hueBar_.y - 1, hueBar_.width + 2, hueBar_.height + 2, 1, packed({119, 134, 148}));
    const HsvColor hsv = rgbToHsv(selected);
    const int markerX = palette_.x + static_cast<int>(std::lround(hsv.saturation * (palette_.width - 1)));
    const int markerY = palette_.y + static_cast<int>(std::lround((1.0 - hsv.value) * (palette_.height - 1)));
    frame.addRectangle(markerX - 4, markerY - 4, 9, 9, 2, packed({0, 0, 0}));
    frame.addRectangle(markerX - 3, markerY - 3, 7, 7, 1, packed({255, 255, 255}));
    const int hueY = hueBar_.y + static_cast<int>(std::lround(hue_ / 359.0 * (hueBar_.height - 1)));
    frame.addRectangle(hueBar_.x - 3, hueY - 2, hueBar_.width + 6, 5, 1, packed({255, 255, 255}));
    const int previewX = presets_.x;
    frame.addFilledRectangle(previewX, palette_.y, std::min(112, presets_.width), 49, packed(selected));
    frame.addRectangle(previewX, palette_.y, std::min(112, presets_.width), 49, 1, packed({173, 188, 198}));
    frame.addText(previewX + std::min(126, presets_.width), palette_.y + 15, std::max(1, presets_.width - 126), 20, hex(selected), packed({239, 246, 249}), 0, packed({20, 27, 35}));
    for (std::size_t index = 0; index < Presets.size(); ++index) {
        const int column = static_cast<int>(index % 6);
        const int row = static_cast<int>(index / 6);
        const int cellWidth = std::max(1, presets_.width / 6);
        const int cellHeight = std::max(1, presets_.height / 2);
        const int swatchX = presets_.x + column * cellWidth + 2;
        const int swatchY = presets_.y + row * cellHeight + 2;
        frame.addFilledRectangle(swatchX, swatchY, cellWidth - 4, cellHeight - 4, packed(Presets[index]));
        frame.addRectangle(swatchX, swatchY, cellWidth - 4, cellHeight - 4, selected == Presets[index] ? 2 : 1, packed(selected == Presets[index] ? RgbColor{255, 255, 255} : RgbColor{134, 150, 166}));
    }
}

}
