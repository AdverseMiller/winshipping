#pragma once

#include "input/MouseMotion.hpp"
#include "platform/InputState.hpp"

#include <X11/Xlib.h>

#include <cstdint>
#include <string>

namespace Winshipping::Platform::Linux {

class X11Input {
  public:
    X11Input() = default;
    X11Input(const X11Input&) = delete;
    X11Input& operator=(const X11Input&) = delete;
    ~X11Input();

    bool initialize(std::string& error);
    void poll();
    const InputState& state() const { return state_; }
    bool isDown(std::uint8_t key) const { return state_.isDown(key); }
    bool mouseReady() const;
    bool sendAimMovement(double pitchDegrees, double yawDegrees, double degreesPerCount);
    void resetAimMovement() { mouseMotion_.reset(); }
    void setTargetWindow(Window window) { targetWindow_ = window; }
    bool targetFocused() const;

  private:
    bool keysymDown(const char keymap[32], KeySym symbol) const;

    Display* display_{};
    Window root_{};
    Window targetWindow_{};
    InputState state_{};
    MouseMotion mouseMotion_{};
    bool xtestAvailable_{};
};

}
