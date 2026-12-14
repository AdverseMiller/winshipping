#include "platform/ps4/input/PadInput.hpp"

#include <cassert>

using namespace Winshipping::Ps4::Input;

int main() {
    const auto empty = translatePadButtons(0);
    assert(!empty.isDown(Winshipping::Platform::Key::Menu));
    assert(!translatePadButtons(PadButton::Options).isDown(Winshipping::Platform::Key::Menu));
    assert(!translatePadButtons(PadButton::TouchPad).isDown(Winshipping::Platform::Key::Menu));
    const auto open = translatePadButtons(PadButton::Options | PadButton::TouchPad);
    assert(open.isDown(Winshipping::Platform::Key::Menu));
    const auto navigation = translatePadButtons(PadButton::Up | PadButton::Right | PadButton::Down | PadButton::Left | PadButton::Cross | PadButton::Circle | PadButton::Triangle | PadButton::Square | PadButton::L1 | PadButton::L2);
    assert(navigation.isDown(Winshipping::Platform::Key::Up));
    assert(navigation.isDown(Winshipping::Platform::Key::Right));
    assert(navigation.isDown(Winshipping::Platform::Key::Down));
    assert(navigation.isDown(Winshipping::Platform::Key::Left));
    assert(navigation.isDown(Winshipping::Platform::Key::Confirm));
    assert(navigation.isDown(Winshipping::Platform::Key::Cancel));
    assert(navigation.isDown(Winshipping::Platform::Key::Category));
    assert(navigation.isDown(0x20));
    assert(navigation.isDown(0xA0));
    assert(navigation.isDown(0x02));
    assert(!navigation.isDown(Winshipping::Platform::Key::Menu));
    assert(!navigation.pointerAvailable);
}
