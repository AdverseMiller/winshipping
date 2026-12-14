#pragma once

#include "app/MenuSettings.hpp"
#include "app/RefreshRate.hpp"
#include "overlay/OverlayPrimitives.hpp"
#include "platform/InputState.hpp"
#include "ui/ColorPicker.hpp"
#include "ui/UiDrawList.hpp"
#ifdef WINSHIPPING_PS4
#include "platform/ps4/display/shell/runtime/ManualTeleportStatus.h"
#endif

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Winshipping::Ui {

using MenuInputState = Winshipping::Platform::InputState;

class ControlMenu {
  public:
    using PersistCallback = std::function<void()>;

    bool update(const MenuInputState& input, OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, const PersistCallback& persist);
    void setMaximumOverlayRefreshRateHz(std::uint16_t limit);
    void setPeriodicRefreshEnabled(bool enabled) { periodicRefreshEnabled_ = enabled; }
    void setGameAttached(bool attached) { if (gameAttached_ != attached) { gameAttached_ = attached; forceBuild_ = true; } }
    bool setCannonAgentStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { if (cannonAgentStatus_ == status) return false; cannonAgentStatus_ = status; if (visible_) { build(viewport, settings); forceBuild_ = false; } return visible_; }
#ifdef WINSHIPPING_PS4
    bool setManualTeleportStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { if (manualTeleportStatus_ == status) return false; manualTeleportStatus_ = status; if (visible_) { build(viewport, settings); forceBuild_ = false; } return visible_; }
    bool setBoatProjectileStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { if (boatProjectileStatus_ == status) return false; boatProjectileStatus_ = status; if (visible_) { build(viewport, settings); forceBuild_ = false; } return visible_; }
    bool setCannonNoSweepStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { if (cannonNoSweepStatus_ == status) return false; cannonNoSweepStatus_ = status; if (visible_) { build(viewport, settings); forceBuild_ = false; } return visible_; }
    bool setMacHookStatus(std::string status, std::string slots, std::string hits, std::string real, std::string replacement, OverlayViewport viewport, const MenuSettings& settings);
#endif
    bool visible() const { return visible_; }
    const Vancar::Ui::UiDrawList& frame() const { return frame_; }

  private:
    struct Rect {
        int x{}, y{}, width{}, height{};
        bool contains(int pointX, int pointY) const { return pointX >= x && pointY >= y && pointX < x + width && pointY < y + height; }
    };
    enum class Tab : unsigned { Aim, Weapons, Visuals, Vehicles, Blacklist, Misc, Keywords, Count };

    unsigned rowCount(const MenuSettings& settings) const;
    bool edge(const MenuInputState& input, std::uint8_t key) const;
    bool repeated(const MenuInputState& input, std::uint8_t key, std::chrono::steady_clock::time_point now);
    bool changeValue(int direction, bool activate, MenuSettings& effective, MenuSettings& persistent);
    bool sliderValue(unsigned row, int pointerX, MenuSettings& effective, MenuSettings& persistent);
    bool sliderRow(unsigned row, const MenuSettings& settings) const;
    bool optionalSliderRow(unsigned row) const;
    bool navigate(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged);
    void beginRefreshRateEdit(const MenuSettings& settings);
    bool handleRefreshRateEdit(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged);
    void beginTeleportDelayEdit(const MenuSettings& settings, bool floor);
    bool handleTeleportDelayEdit(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged);
    bool handleKeywordEdit(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged);
    bool moveControllerTextSelection(const MenuInputState& input, std::chrono::steady_clock::time_point now, std::string_view characters);
    void build(OverlayViewport viewport, const MenuSettings& settings);
    void drawRow(unsigned index, std::string_view label, std::string_view value, bool selected, bool enabled, bool slider = false, double fraction = 0.0, unsigned depth = 0);
    void drawColorRow(unsigned index, std::string_view label, RgbColor color);
    void drawText(Rect rect, std::string_view value, std::uint32_t color, bool centered = false, std::uint32_t backdrop = 0);

    Vancar::Ui::UiDrawList frame_;
    ColorPicker colorPicker_;
    MenuInputState previous_{};
    std::array<Rect, 7> tabBounds_{};
    std::array<Rect, 24> rowBounds_{};
    std::array<Rect, 24> controlBounds_{};
    std::array<unsigned, 7> lastOptionFocus_{{1, 1, 1, 1, 1, 1, 1}};
    std::array<std::chrono::steady_clock::time_point, 256> repeatAt_{};
    std::optional<unsigned> pointerDragRow_;
    std::chrono::steady_clock::time_point nextBuild_{};
    Tab tab_{Tab::Aim};
    unsigned focus_{};
    bool visible_{};
    bool forceBuild_{true};
    bool periodicRefreshEnabled_{true};
    bool previousShift_{};
    bool pickerOpen_{};
    bool capturingAimKey_{};
    bool editingRefreshRate_{};
    bool editingTeleportDelay_{};
    bool editingTeleportDelayFloor_{};
    bool invalidTeleportDelay_{};
    bool replaceTeleportDelayOnDigit_{};
    bool editingKeyword_{};
    bool invalidKeyword_{};
    bool replaceRefreshRateOnDigit_{};
    bool invalidRefreshRate_{};
    bool controllerTextMode_{};
    unsigned controllerTextIndex_{};
    std::string refreshRateBuffer_;
    std::string teleportDelayBuffer_;
    std::uint16_t maximumOverlayRefreshRateHz_{Winshipping::App::MaximumOverlayRefreshRateHz};
    std::string keywordBuffer_;
    unsigned editingColorIndex_{};
    unsigned blacklistPage_{};
    unsigned keywordPage_{};
    bool pointerDragPicker_{};
    bool gameAttached_{};
    int cannonAgentStatus_{-9};
#ifdef WINSHIPPING_PS4
    int manualTeleportStatus_{WINSHIPPING_MANUAL_WAIT_MATCH};
    int boatProjectileStatus_{};
    int cannonNoSweepStatus_{};
    std::string macHookStatus_{"MAC HOOK: OFFLINE"};
    std::string macHookSlots_{"SLOTS: GAME:-- EOS:--"};
    std::string macHookHits_{"HITS: GAME:-- EOS:--"};
    std::string realMac_{"REAL: --"};
    std::string replacementMac_{"FAKE: --"};
#endif
    int panelX_{}, panelY_{}, panelWidth_{}, panelHeight_{};
    int contentX_{}, contentWidth_{}, rowStartY_{};
    int rowHeight_{36};
};

}
