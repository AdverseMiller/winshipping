#pragma once

#include "Unreal.hpp"
#include "app/MenuSettings.hpp"
#include "overlay/BoxFrame.hpp"
#include "platform/ps4/display/Ps4OverlayBackend.hpp"
#include "platform/ps4/input/PadMenuSession.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Ps4::Game {

inline constexpr std::uint16_t MaximumPs4OverlayRefreshHz = 60;

struct RuntimeFrameSink {
    void* context{};
    bool (*open)(void*, OverlayViewport){};
    bool (*present)(void*, const std::uint8_t*, std::size_t){};
    void (*close)(void*){};
};

class RuntimeSession {
  public:
    RuntimeSession(OverlayViewport viewport, MenuSettings settings, RuntimeFrameSink sink, bool initialMenuVisible = false);
    ~RuntimeSession();
    RuntimeSession(const RuntimeSession&) = delete;
    RuntimeSession& operator=(const RuntimeSession&) = delete;

    bool updatePad(std::uint32_t buttons, std::chrono::steady_clock::time_point now, const Ui::ControlMenu::PersistCallback& persist);
    std::optional<std::string> blacklistAtCrosshair(const std::vector<Unreal::ItemMarker>& markers, const Ui::ControlMenu::PersistCallback& persist);
    void setGameAttached(bool attached);
    bool publish(const std::vector<Unreal::PlayerBox>& boxes, const Vancar::Ui::UiDrawList* overlayUi);
    void disconnect();
    bool connected() const { return sinkOpen_ && backend_.running(); }
    bool menuVisible() const { return menu_.visible(); }
    const MenuSettings& settings() const { return effective_; }
    const MenuSettings& savedSettings() const { return persistent_; }

  private:
    OverlayViewport viewport_;
    MenuSettings effective_;
    MenuSettings persistent_;
    RuntimeFrameSink sink_;
    Input::PadMenuSession menu_;
    Ps4OverlayBackend backend_;
    bool sinkOpen_{};
    bool blacklistChordDown_{};
};

}
