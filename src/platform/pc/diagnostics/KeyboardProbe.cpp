#include "platform/pc/diagnostics/KeyboardProbe.hpp"

#include "platform/pc/memory/NativeMemory.hpp"

#include <chrono>
#include <ostream>
#include <thread>

namespace Winshipping::Diagnostics {

bool probeKeyboard(WindowsKernel& os, std::ostream& output) {
    GuestKeyboard keyboard;
    const auto resolveStart = std::chrono::steady_clock::now();
    if (os.keyboard(&keyboard) != 0) return false;
    const auto resolveTime = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - resolveStart);
    output << "keyboard probe: resolved in " << resolveTime.count() << " ms; watching Right Shift and arrow keys for 15 seconds\n" << std::flush;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    int previous = -1;
    unsigned failures = 0;
    unsigned samples = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        GuestKeyboardState state;
        if (keyboard.state(&state) != 0) {
            ++failures;
        } else {
            ++samples;
            const int mask = static_cast<int>(state.is_down(0xA1)) | (static_cast<int>(state.is_down(0x25)) << 1) | (static_cast<int>(state.is_down(0x26)) << 2) | (static_cast<int>(state.is_down(0x27)) << 3) | (static_cast<int>(state.is_down(0x28)) << 4);
            if (mask != previous) output << "keyboard probe: shift=" << static_cast<bool>(mask & 1) << " left=" << static_cast<bool>(mask & 2) << " up=" << static_cast<bool>(mask & 4) << " right=" << static_cast<bool>(mask & 8) << " down=" << static_cast<bool>(mask & 16) << '\n' << std::flush;
            previous = mask;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    output << "keyboard probe: samples=" << samples << " read_failures=" << failures << '\n';
    return samples > 0;
}

}
