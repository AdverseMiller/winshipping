#pragma once

#include "platform/pc/input/EvdevMouse.hpp"
#include "input/MouseMotion.hpp"
#include "platform/pc/memory/NativeMemory.hpp"
#include "platform/InputState.hpp"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace Winshipping::Platform::Pc {

class InputBackend {
  public:
    bool initialize(WindowsKernel& os, bool pointerEnabled);
    void poll(WindowsKernel& os, std::chrono::steady_clock::time_point now);
    const InputState& state() const { return state_; }
    bool keyboardAvailable() const { return keyboardAvailable_; }
    bool isDown(std::uint8_t key) { return keyboardAvailable_ ? state_.isDown(key) : keyboard_.is_down(static_cast<int>(key)); }
    void ensureMouse(const std::string& domain, const std::optional<std::string>& preferredPath, std::chrono::steady_clock::time_point now);
    bool mouseReady() const { return !mouse_.path().empty(); }
    bool sendAimMovement(double pitchDegrees, double yawDegrees, double degreesPerCount);
    void resetAimMovement() { mouseMotion_.reset(); }

  private:
    GuestKeyboard keyboard_;
    GuestCursor cursor_;
    EvdevMouse mouse_;
    MouseMotion mouseMotion_;
    InputState state_;
    std::chrono::steady_clock::time_point nextKeyboardRefresh_{};
    std::chrono::steady_clock::time_point nextMouseOpenRetry_{};
    std::string lastMouseError_;
    bool pointerEnabled_{};
    bool pointerAvailable_{};
    bool keyboardAvailable_{};
    bool keyboardStateFailed_{};
};

}
