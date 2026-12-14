#pragma once

#include "overlay/Color.hpp"
#include "ui/UiDrawList.hpp"

#include <optional>
#include <string_view>

namespace Winshipping::Ui {

struct HsvColor {
    double hue{};
    double saturation{};
    double value{};
};

HsvColor rgbToHsv(RgbColor color);
RgbColor hsvToRgb(HsvColor color);

class ColorPicker {
  public:
    void layout(int x, int y, int width, int height);
    void open(RgbColor color);
    static RgbColor stepPreset(RgbColor current, int direction);
    RgbColor adjust(RgbColor current, int hueSteps, int saturationSteps, int valueSteps);
    bool contains(int x, int y) const;
    std::optional<RgbColor> pick(int x, int y, RgbColor current);
    void draw(Vancar::Ui::UiDrawList& frame, RgbColor color, std::string_view title) const;

  private:
    struct Rect {
        int x{}, y{}, width{}, height{};
        bool contains(int pointX, int pointY) const { return pointX >= x && pointY >= y && pointX < x + width && pointY < y + height; }
    };

    Rect panel_{};
    Rect palette_{};
    Rect hueBar_{};
    Rect presets_{};
    double hue_{};
};

}
