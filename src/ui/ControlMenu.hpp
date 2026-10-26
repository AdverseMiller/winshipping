#pragma once

#include "app/MenuSettings.hpp"
#include "overlay/OverlayPrimitives.hpp"
#include "ui/UiDrawList.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace Winshipping::Ui {

struct MenuInputState {
    std::array<std::uint8_t, 256> down{};
    std::int32_t pointerX{};
    std::int32_t pointerY{};
    bool pointerAvailable{};

    bool isDown(std::uint8_t key) const { return down[key] != 0; }
};

class ControlMenu {
  public:
    using PersistCallback = std::function<void()>;

    bool update(const MenuInputState& input, OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, const PersistCallback& persist);
    bool visible() const { return visible_; }
    const Vancar::Ui::UiDrawList& frame() const { return frame_; }

  private:
    struct Rect {
        int x{}, y{}, width{}, height{};
        bool contains(int pointX, int pointY) const { return pointX >= x && pointY >= y && pointX < x + width && pointY < y + height; }
    };
    enum class Tab : unsigned { Aim, Weapons, Visuals, Misc, Count };

    unsigned rowCount() const;
    bool edge(const MenuInputState& input, std::uint8_t key) const;
    bool repeated(const MenuInputState& input, std::uint8_t key, std::chrono::steady_clock::time_point now);
    bool changeValue(int direction, bool activate, MenuSettings& effective, MenuSettings& persistent);
    bool sliderValue(unsigned row, int pointerX, MenuSettings& effective, MenuSettings& persistent);
    bool sliderRow(unsigned row) const;
    bool optionalSliderRow(unsigned row) const;
    bool navigate(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged);
    void build(OverlayViewport viewport, const MenuSettings& settings);
    void drawRow(unsigned index, std::string_view label, std::string_view value, bool selected, bool enabled, bool slider = false, double fraction = 0.0);
    void drawText(Rect rect, std::string_view value, std::uint32_t color, bool centered = false);

    Vancar::Ui::UiDrawList frame_;
    MenuInputState previous_{};
    std::array<Rect, 4> tabBounds_{};
    std::array<Rect, 16> rowBounds_{};
    std::array<Rect, 16> controlBounds_{};
    std::array<std::chrono::steady_clock::time_point, 256> repeatAt_{};
    std::optional<unsigned> pointerDragRow_;
    std::chrono::steady_clock::time_point nextBuild_{};
    Tab tab_{Tab::Aim};
    unsigned focus_{};
    bool visible_{};
    bool forceBuild_{true};
    bool previousShift_{};
    int panelX_{}, panelY_{}, panelWidth_{}, panelHeight_{};
    int rowHeight_{29};
};

}
