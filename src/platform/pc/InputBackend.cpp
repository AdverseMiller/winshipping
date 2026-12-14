#include "platform/pc/InputBackend.hpp"

#include <algorithm>
#include <iostream>
#include <utility>

namespace Winshipping::Platform::Pc {

bool InputBackend::initialize(WindowsKernel& os, bool pointerEnabled) {
    if (os.keyboard(&keyboard_) != 0) return false;
    pointerEnabled_ = pointerEnabled;
    pointerAvailable_ = pointerEnabled_ && os.cursor(&cursor_) == 0;
    nextKeyboardRefresh_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    return true;
}

void InputBackend::poll(WindowsKernel& os, std::chrono::steady_clock::time_point now) {
    if (now >= nextKeyboardRefresh_) {
        GuestKeyboard refreshed;
        if (os.keyboard(&refreshed) == 0) keyboard_ = std::move(refreshed);
        nextKeyboardRefresh_ = now + std::chrono::seconds(2);
    }
    GuestKeyboardState keyboardState;
    keyboardAvailable_ = keyboard_.state(&keyboardState) == 0;
    if (!keyboardAvailable_) {
        if (!keyboardStateFailed_) std::cerr << "guest keyboard state unavailable; refreshing the Windows session binding\n";
        keyboardStateFailed_ = true;
        nextKeyboardRefresh_ = std::min(nextKeyboardRefresh_, now + std::chrono::milliseconds(500));
    } else if (keyboardStateFailed_) {
        std::cerr << "guest keyboard state recovered\n";
        keyboardStateFailed_ = false;
    }
    state_.down.fill(0);
    if (keyboardAvailable_) {
        for (unsigned key = 0; key < state_.down.size(); ++key) state_.down[key] = keyboardState.is_down(static_cast<int>(key)) ? 1 : 0;
    }
    state_.pointerAvailable = false;
    if (!pointerAvailable_) return;
    GuestCursorPosition pointer{};
    if (cursor_.position(&pointer) != 0) return;
    state_.pointerX = pointer.x;
    state_.pointerY = pointer.y;
    state_.pointerAvailable = true;
}

void InputBackend::ensureMouse(const std::string& domain, const std::optional<std::string>& preferredPath, std::chrono::steady_clock::time_point now) {
    if (mouseReady() || now < nextMouseOpenRetry_) return;
    std::string error;
    if (mouse_.openForDomain(domain, preferredPath, error)) {
        std::cerr << "guest mouse input: " << mouse_.path() << '\n';
        lastMouseError_.clear();
        return;
    }
    if (error != lastMouseError_) std::cerr << "guest mouse input unavailable: " << error << '\n';
    lastMouseError_ = error;
    nextMouseOpenRetry_ = now + std::chrono::seconds(2);
}

bool InputBackend::sendAimMovement(double pitchDegrees, double yawDegrees, double degreesPerCount) {
    if (!mouseReady()) { resetAimMovement(); return false; }
    const MouseCounts counts = mouseMotion_.step(pitchDegrees, yawDegrees, degreesPerCount);
    std::string error;
    if (!mouse_.sendRelative(counts.x, counts.y, error)) {
        resetAimMovement();
        if (error != lastMouseError_) std::cerr << "guest mouse input failed: " << error << '\n';
        lastMouseError_ = error;
        return false;
    }
    lastMouseError_.clear();
    return true;
}

}
