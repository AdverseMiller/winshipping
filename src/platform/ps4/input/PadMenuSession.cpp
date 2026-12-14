#include "platform/ps4/input/PadMenuSession.hpp"

namespace Winshipping::Ps4::Input {
namespace {

constexpr std::uint32_t MenuChord = PadButton::Options | PadButton::TouchPad;
constexpr std::uint32_t MenuControls = MenuChord | PadButton::Up | PadButton::Right | PadButton::Down | PadButton::Left | PadButton::Cross | PadButton::Circle | PadButton::Triangle | PadButton::Square | PadButton::L1 | PadButton::L2;

}

PadMenuUpdate PadMenuSession::update(std::uint32_t buttons, OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, const Ui::ControlMenu::PersistCallback& persist) {
    const std::uint32_t originalButtons = buttons;
    if (suppressInitialMenuChordUntilRelease_) {
        if ((buttons & MenuChord) == MenuChord) buttons &= ~MenuChord;
        else suppressInitialMenuChordUntilRelease_ = false;
    }
    const bool wasVisible = menu_.visible();
    const bool changed = menu_.update(translatePadButtons(buttons), viewport, now, effective, persistent, persist);
    std::uint32_t consumed = 0;
    if (wasVisible || menu_.visible()) consumed = originalButtons & MenuControls;
    if ((originalButtons & MenuChord) == MenuChord) consumed |= MenuChord;
    return PadMenuUpdate{changed, menu_.visible(), consumed};
}

bool PadMenuSession::openInitially(OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent) {
    if (menu_.visible()) return true;
    menu_.update(translatePadButtons(MenuChord), viewport, now, effective, persistent, {});
    menu_.update(translatePadButtons(0u), viewport, now, effective, persistent, {});
    suppressInitialMenuChordUntilRelease_ = menu_.visible();
    return menu_.visible();
}

}
