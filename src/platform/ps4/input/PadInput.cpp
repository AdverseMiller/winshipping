#include "platform/ps4/input/PadInput.hpp"

namespace Winshipping::Ps4::Input {

Platform::InputState translatePadButtons(std::uint32_t buttons) {
    Platform::InputState input;
    input.controllerText = true;
    input.down[Platform::Key::Menu] = (buttons & (PadButton::TouchPad | PadButton::Options)) == (PadButton::TouchPad | PadButton::Options);
    input.down[Platform::Key::Up] = (buttons & PadButton::Up) != 0;
    input.down[Platform::Key::Right] = (buttons & PadButton::Right) != 0;
    input.down[Platform::Key::Down] = (buttons & PadButton::Down) != 0;
    input.down[Platform::Key::Left] = (buttons & PadButton::Left) != 0;
    input.down[Platform::Key::Confirm] = (buttons & PadButton::Cross) != 0;
    input.down[Platform::Key::Cancel] = (buttons & PadButton::Circle) != 0;
    input.down[Platform::Key::Category] = (buttons & PadButton::Triangle) != 0;
    input.down[0x20] = (buttons & PadButton::Square) != 0;
    input.down[0xA0] = (buttons & PadButton::L1) != 0;
    input.down[0x02] = (buttons & PadButton::L2) != 0;
    return input;
}

}
