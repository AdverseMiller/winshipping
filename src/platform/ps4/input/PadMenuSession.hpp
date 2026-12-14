#pragma once

#include "platform/ps4/input/PadInput.hpp"
#include "ui/ControlMenu.hpp"

#include <chrono>
#include <cstdint>
#include <utility>

namespace Winshipping::Ps4::Input {

struct PadMenuUpdate {
    bool changed{};
    bool visible{};
    std::uint32_t consumedButtons{};
};

class PadMenuSession {
  public:
    PadMenuUpdate update(std::uint32_t buttons, OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, const Ui::ControlMenu::PersistCallback& persist);
    bool openInitially(OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent);
    void setMaximumOverlayRefreshRateHz(std::uint16_t limit) { menu_.setMaximumOverlayRefreshRateHz(limit); }
    void setPeriodicRefreshEnabled(bool enabled) { menu_.setPeriodicRefreshEnabled(enabled); }
    void setGameAttached(bool attached) { menu_.setGameAttached(attached); }
    bool setCannonAgentStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { return menu_.setCannonAgentStatus(status, viewport, settings); }
    bool setManualTeleportStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { return menu_.setManualTeleportStatus(status, viewport, settings); }
    bool setBoatProjectileStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { return menu_.setBoatProjectileStatus(status, viewport, settings); }
    bool setCannonNoSweepStatus(int status, OverlayViewport viewport, const MenuSettings& settings) { return menu_.setCannonNoSweepStatus(status, viewport, settings); }
    bool setMacHookStatus(std::string status, std::string slots, std::string hits, std::string real, std::string replacement, OverlayViewport viewport, const MenuSettings& settings) { return menu_.setMacHookStatus(std::move(status), std::move(slots), std::move(hits), std::move(real), std::move(replacement), viewport, settings); }
    bool visible() const { return menu_.visible(); }
    const Vancar::Ui::UiDrawList& frame() const { return menu_.frame(); }

  private:
    Ui::ControlMenu menu_;
    bool suppressInitialMenuChordUntilRelease_{};
};

}
