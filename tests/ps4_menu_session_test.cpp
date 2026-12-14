#include "platform/ps4/input/PadMenuSession.hpp"
#include "platform/ps4/input/PadSampleContinuity.hpp"
#include "ui/BitmapFont.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Winshipping::Platform::InputState;
using Winshipping::Ps4::Input::PadButton::Circle;
using Winshipping::Ps4::Input::PadButton::Cross;
using Winshipping::Ps4::Input::PadButton::Down;
using Winshipping::Ps4::Input::PadButton::L2;
using Winshipping::Ps4::Input::PadButton::Options;
using Winshipping::Ps4::Input::PadButton::R2;
using Winshipping::Ps4::Input::PadButton::Square;
using Winshipping::Ps4::Input::PadButton::TouchPad;
using Winshipping::Ps4::Input::PadButton::Triangle;
using Winshipping::Ps4::Input::PadButton::Up;

constexpr OverlayViewport Viewport{1280, 720};

std::vector<std::uint32_t> raster(const Vancar::Ui::UiDrawList& frame) {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(Viewport.width) * Viewport.height);
    const auto store = [](void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * Viewport.width + x) = color; };
    Vancar::Ui::rasterizeUi(frame, Viewport.width, Viewport.height, &pixels, store);
    return pixels;
}

bool containsText(const Vancar::Ui::UiDrawList& frame, std::string_view text) {
    return std::any_of(frame.commands().begin(), frame.commands().end(), [&](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == text; });
}

bool platformTextDifference(std::string_view pc, std::string_view ps4) {
    if (pc == "Up/Down browse   Left/Right edit   Tab switch   Enter/Space") return ps4 == "D-pad move/edit  Triangle focus  X/Square select  Circle back";
    if (pc == "Targeting and response" || pc == "Enable aim assist to configure targeting") return ps4 == "Aim output unavailable on PS4";
    if (pc == "Aim at a loot icon and press O to hide its item type") return ps4 == "Menu closed: TouchPad+L1+Square hides aimed loot";
    if (pc == "Right Mouse") return ps4 == "UNAVAILABLE";
    return false;
}

class MenuPair {
  public:
    Winshipping::Ps4::Input::PadMenuUpdate step(std::uint32_t buttons, std::uint8_t logicalKey = 0) {
        InputState pcInput;
        if (logicalKey) pcInput.down[logicalKey] = 1;
        const bool pcChanged = pcMenu_.update(pcInput, Viewport, now_, pcEffective_, pcPersistent_, [&]() { ++pcSaves_; });
        const auto ps4 = ps4Menu_.update(buttons, Viewport, now_, ps4Effective_, ps4Persistent_, [&]() { ++ps4Saves_; });
        assert(pcChanged == ps4.changed);
        assert(pcMenu_.visible() == ps4.visible);
        assert(pcEffective_.aimEnabled == ps4Effective_.aimEnabled);
        assert(pcEffective_.boxes == ps4Effective_.boxes);
        assert(pcPersistent_.aimEnabled == ps4Persistent_.aimEnabled);
        assert(pcPersistent_.boxes == ps4Persistent_.boxes);
        assert(pcSaves_ == ps4Saves_);
        now_ += std::chrono::milliseconds(20);
        return ps4;
    }

    Winshipping::Ps4::Input::PadMenuUpdate press(std::uint32_t buttons, std::uint8_t logicalKey) {
        const auto result = step(buttons, logicalKey);
        step(0);
        return result;
    }

    void assertSameFrame() const {
        const auto& pcFrame = pcMenu_.frame();
        const auto& ps4Frame = ps4Menu_.frame();
        const auto& pcCommands = pcFrame.commands();
        const auto& ps4Commands = ps4Frame.commands();
        assert(pcCommands.size() == ps4Commands.size());
        std::vector<std::size_t> platformTextRows;
        for (std::size_t index = 0; index < pcCommands.size(); ++index) {
            const auto& pc = pcCommands[index];
            const auto& ps4 = ps4Commands[index];
            assert(pc.type == ps4.type && pc.y == ps4.y && pc.height == ps4.height && pc.color == ps4.color && pc.background == ps4.background && pc.textBackdrop == ps4.textBackdrop);
            const std::string_view pcText(pc.text.data(), pc.textLength);
            const std::string_view ps4Text(ps4.text.data(), ps4.textLength);
            if (pc.type == Vancar::Ui::UiCommandType::Text && pcText != ps4Text) {
                assert(platformTextDifference(pcText, ps4Text));
                platformTextRows.push_back(index);
            } else {
                assert(pc.x == ps4.x && pc.width == ps4.width && pc.x2 == ps4.x2 && pc.y2 == ps4.y2 && pc.thickness == ps4.thickness && pcText == ps4Text && pc.bitmap == ps4.bitmap);
            }
        }
        const auto pcPixels = raster(pcFrame);
        const auto ps4Pixels = raster(ps4Frame);
        assert(pcPixels.size() == ps4Pixels.size());
        for (std::size_t index = 0; index < pcPixels.size(); ++index) {
            if (pcPixels[index] == ps4Pixels[index]) continue;
            const int x = static_cast<int>(index % Viewport.width);
            const int y = static_cast<int>(index / Viewport.width);
            const auto inside = [=](const Vancar::Ui::UiCommand& command) { return x >= command.x && x < command.x + command.width && y >= command.y && y < command.y + command.height; };
            assert(std::any_of(platformTextRows.begin(), platformTextRows.end(), [&](std::size_t row) { return inside(pcCommands[row]) || inside(ps4Commands[row]); }));
        }
    }
    void setGameAttached(bool attached) { pcMenu_.setGameAttached(attached); ps4Menu_.setGameAttached(attached); step(0); }
    const Winshipping::Ui::ControlMenu& pcMenu() const { return pcMenu_; }
    const Winshipping::Ps4::Input::PadMenuSession& ps4Menu() const { return ps4Menu_; }
    const MenuSettings& ps4Settings() const { return ps4Effective_; }
    unsigned saves() const { return ps4Saves_; }

  private:
    MenuSettings pcEffective_;
    MenuSettings pcPersistent_{pcEffective_};
    MenuSettings ps4Effective_;
    MenuSettings ps4Persistent_{ps4Effective_};
    Winshipping::Ui::ControlMenu pcMenu_;
    Winshipping::Ps4::Input::PadMenuSession ps4Menu_;
    std::chrono::steady_clock::time_point now_{};
    unsigned pcSaves_{};
    unsigned ps4Saves_{};
};

void testPadSampleContinuity() {
    using Winshipping::Ps4::Input::PadReadError;
    using Winshipping::Ps4::Input::PadReadResult;
    using Winshipping::Ps4::Input::PadSampleContinuity;
    constexpr std::uint32_t chord = Options | TouchPad;
    const auto start = std::chrono::steady_clock::time_point{};
    PadReadResult live;
    live.error = PadReadError::None;
    live.user = 17;
    live.handle = 9;
    live.state = {chord, true, 1};
    PadReadResult failed = live;
    failed.error = PadReadError::ReadFailed;
    failed.state = {};
    PadSampleContinuity continuity;
    Winshipping::Ps4::Input::PadMenuSession menu;
    MenuSettings effective;
    MenuSettings persistent = effective;
    const auto apply = [&](const PadReadResult& sample, std::chrono::steady_clock::time_point now) { menu.update(continuity.update(sample, now), Viewport, now, effective, persistent, {}); };
    apply(live, start);
    assert(menu.visible());
    apply(failed, start + std::chrono::milliseconds(25));
    assert(menu.visible());
    apply(live, start + std::chrono::milliseconds(50));
    assert(menu.visible());
    live.state.buttons = 0;
    apply(live, start + std::chrono::milliseconds(75));
    live.state.buttons = chord;
    apply(live, start + std::chrono::milliseconds(100));
    assert(!menu.visible());

    PadReadResult disconnected = live;
    disconnected.error = PadReadError::Disconnected;
    assert(continuity.update(disconnected, start + std::chrono::milliseconds(125)) == 0);
    assert(continuity.update(failed, start + std::chrono::milliseconds(150)) == 0);
    assert(continuity.update(live, start + std::chrono::milliseconds(175)) == chord);
    PadReadResult changedHandle = failed;
    changedHandle.handle = 10;
    assert(continuity.update(changedHandle, start + std::chrono::milliseconds(200)) == 0);
    assert(continuity.update(failed, start + std::chrono::milliseconds(225)) == 0);

    PadSampleContinuity expiring;
    assert(expiring.update(live, start) == chord);
    assert(expiring.update(failed, start + PadSampleContinuity::MaximumReadFailureHold) == chord);
    assert(expiring.update(failed, start + PadSampleContinuity::MaximumReadFailureHold + std::chrono::milliseconds(1)) == 0);
    assert(expiring.update(live, start + std::chrono::milliseconds(100)) == 0);
    live.state.buttons = chord | Winshipping::Ps4::Input::PadButton::Right;
    assert(expiring.update(live, start + std::chrono::milliseconds(125)) == Winshipping::Ps4::Input::PadButton::Right);
    live.state.buttons = 0;
    assert(expiring.update(live, start + std::chrono::milliseconds(150)) == 0);
    live.state.buttons = chord;
    assert(expiring.update(live, start + std::chrono::milliseconds(175)) == chord);

    PadSampleContinuity recovering;
    Winshipping::Ps4::Input::PadMenuSession recoveredMenu;
    MenuSettings recoveredEffective;
    MenuSettings recoveredPersistent = recoveredEffective;
    const auto updateRecovered = [&](const PadReadResult& sample, std::chrono::steady_clock::time_point now) { recoveredMenu.update(recovering.update(sample, now), Viewport, now, recoveredEffective, recoveredPersistent, {}); };
    updateRecovered(live, start);
    assert(recoveredMenu.visible());
    updateRecovered(failed, start + std::chrono::milliseconds(100));
    updateRecovered(live, start + std::chrono::milliseconds(125));
    assert(recoveredMenu.visible());
    live.state.buttons = 0;
    updateRecovered(live, start + std::chrono::milliseconds(150));
    live.state.buttons = chord;
    updateRecovered(live, start + std::chrono::milliseconds(175));
    assert(!recoveredMenu.visible());
}

}

int main() {
    testPadSampleContinuity();
    assert(defaultMenuSettingsPath() == "/data/GoldHEN/winshipping/config.ini");
    MenuPair pair;
    constexpr std::uint32_t chord = Options | TouchPad;
    const auto opened = pair.press(chord, Winshipping::Platform::Key::Menu);
    assert(opened.changed && opened.visible && opened.consumedButtons == chord);
    assert(containsText(pair.ps4Menu().frame(), "Aim assist"));
    assert(containsText(pair.ps4Menu().frame(), "Waiting"));
    assert(containsText(pair.pcMenu().frame(), "Targeting and response"));
    assert(containsText(pair.pcMenu().frame(), "Right Mouse"));
    assert(containsText(pair.pcMenu().frame(), "Up/Down browse   Left/Right edit   Tab switch   Enter/Space"));
    assert(!containsText(pair.pcMenu().frame(), "Aim output unavailable on PS4"));
    assert(containsText(pair.ps4Menu().frame(), "Aim output unavailable on PS4"));
    assert(containsText(pair.ps4Menu().frame(), "UNAVAILABLE"));
    assert(containsText(pair.ps4Menu().frame(), "D-pad move/edit  Triangle focus  X/Square select  Circle back"));
    assert(!containsText(pair.ps4Menu().frame(), "Right Mouse"));
    const auto ps4Footer = std::find_if(pair.ps4Menu().frame().commands().begin(), pair.ps4Menu().frame().commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == "D-pad move/edit  Triangle focus  X/Square select  Circle back"; });
    assert(ps4Footer != pair.ps4Menu().frame().commands().end() && ps4Footer->width == Vancar::Ui::bitmapTextWidth("D-pad move/edit  Triangle focus  X/Square select  Circle back"));
    pair.assertSameFrame();
    pair.setGameAttached(true);
    assert(containsText(pair.ps4Menu().frame(), "Connected"));
    pair.assertSameFrame();
    pair.setGameAttached(false);
    assert(containsText(pair.ps4Menu().frame(), "Waiting"));
    for (unsigned index = 0; index < 7; ++index) {
        pair.press(Down, Winshipping::Platform::Key::Down);
        if (index == 1) {
            assert(containsText(pair.pcMenu().frame(), "Include bots"));
            assert(containsText(pair.ps4Menu().frame(), "Include bots"));
        }
        pair.assertSameFrame();
    }

    const auto aimFocus = pair.press(Triangle, Winshipping::Platform::Key::Category);
    assert(aimFocus.changed && aimFocus.consumedButtons == Triangle);
    const auto aimOff = pair.press(Cross, Winshipping::Platform::Key::Confirm);
    assert(aimOff.changed && aimOff.consumedButtons == Cross && !pair.ps4Settings().aimEnabled && pair.saves() == 1);
    pair.assertSameFrame();
    pair.press(Cross, Winshipping::Platform::Key::Confirm);
    assert(pair.ps4Settings().aimEnabled && pair.saves() == 2);
    pair.press(Circle, Winshipping::Platform::Key::Cancel);
    pair.press(Down, Winshipping::Platform::Key::Down);
    pair.press(Down, Winshipping::Platform::Key::Down);
    assert(containsText(pair.ps4Menu().frame(), "Player visuals"));
    pair.press(Triangle, Winshipping::Platform::Key::Category);
    pair.press(Cross, Winshipping::Platform::Key::Confirm);
    assert(!pair.ps4Settings().boxes && pair.saves() == 3);
    pair.press(Square, 0x20);
    assert(pair.ps4Settings().boxes && pair.saves() == 4);
    pair.assertSameFrame();

    const auto aiming = pair.step(L2 | R2, 0x02);
    assert(aiming.visible && aiming.consumedButtons == L2);
    pair.step(0);
    const auto closed = pair.press(chord, Winshipping::Platform::Key::Menu);
    assert(closed.changed && !closed.visible && closed.consumedButtons == chord);
    assert(pair.ps4Menu().frame().empty());
    assert(pair.press(Cross, Winshipping::Platform::Key::Confirm).consumedButtons == 0);

    Winshipping::Ps4::Input::PadMenuSession aimKeyMenu;
    MenuSettings aimKeyEffective;
    MenuSettings aimKeyPersistent = aimKeyEffective;
    std::chrono::steady_clock::time_point aimKeyNow{};
    unsigned aimKeySaves{};
    const auto aimKeyStep = [&](std::uint32_t buttons) {
        const auto result = aimKeyMenu.update(buttons, Viewport, aimKeyNow, aimKeyEffective, aimKeyPersistent, [&]() { ++aimKeySaves; });
        aimKeyNow += std::chrono::milliseconds(20);
        return result;
    };
    const auto aimKeyPress = [&](std::uint32_t buttons) { const auto result = aimKeyStep(buttons); aimKeyStep(0); return result; };
    aimKeyPress(chord);
    aimKeyPress(Triangle);
    aimKeyPress(Down);
    for (const auto button : {Cross, Square, Winshipping::Ps4::Input::PadButton::Left, Winshipping::Ps4::Input::PadButton::Right}) {
        assert(!aimKeyPress(button).changed);
        assert(!containsText(aimKeyMenu.frame(), "Press an aim key or mouse button"));
        assert(containsText(aimKeyMenu.frame(), "UNAVAILABLE"));
        assert(aimKeyEffective.aimKey == 0x02 && aimKeyPersistent.aimKey == 0x02 && aimKeySaves == 0);
    }

    Winshipping::Ps4::Input::PadMenuSession textMenu;
    textMenu.setMaximumOverlayRefreshRateHz(30);
    MenuSettings textEffective;
    textEffective.overlayRefreshRateHz = 30;
    MenuSettings textPersistent = textEffective;
    std::chrono::steady_clock::time_point textNow{};
    unsigned textSaves{};
    const auto textStep = [&](std::uint32_t buttons) {
        textMenu.update(buttons, Viewport, textNow, textEffective, textPersistent, [&]() { ++textSaves; });
        textNow += std::chrono::milliseconds(20);
    };
    const auto textPress = [&](std::uint32_t buttons) { textStep(buttons); textStep(0); };
    textPress(chord);
    for (unsigned index = 0; index < 5; ++index) textPress(Down);
    textPress(Triangle);
    for (unsigned index = 0; index < 4; ++index) textPress(Down);
    textPress(Cross);
    assert(containsText(textMenu.frame(), "Overlay refresh rate (1-30 Hz)"));
    assert(containsText(textMenu.frame(), "30|"));
    assert(containsText(textMenu.frame(), "D-pad L/R: 1 Hz   U/D: 10 Hz"));
    textPress(Winshipping::Ps4::Input::PadButton::Right);
    textPress(Up);
    assert(containsText(textMenu.frame(), "30|"));
    textPress(Down);
    textPress(Winshipping::Ps4::Input::PadButton::Right);
    assert(containsText(textMenu.frame(), "21|"));
    textPress(Triangle);
    assert(textEffective.overlayRefreshRateHz == 21 && textPersistent.overlayRefreshRateHz == 21 && textSaves == 1);
    textPress(Cross);
    textPress(Winshipping::Ps4::Input::PadButton::Left);
    textPress(Circle);
    assert(textEffective.overlayRefreshRateHz == 21 && textPersistent.overlayRefreshRateHz == 21 && textSaves == 1);
    textPress(Cross);
    textPress(Square);
    assert(containsText(textMenu.frame(), "30|"));
    textPress(Cross);
    assert(textEffective.overlayRefreshRateHz == 30 && textPersistent.overlayRefreshRateHz == 30 && textSaves == 2);
    textPress(Cross);
    for (unsigned index = 0; index < 3; ++index) textPress(Down);
    textPress(Winshipping::Ps4::Input::PadButton::Left);
    assert(containsText(textMenu.frame(), "1|"));
    textPress(Cross);
    assert(textEffective.overlayRefreshRateHz == 1 && textPersistent.overlayRefreshRateHz == 1 && textSaves == 3);
    textPress(Circle);
    textPress(Down);
    textPress(Triangle);
    textPress(Down);
    textPress(Cross);
    assert(containsText(textMenu.frame(), "Ground item keyword"));
    assert(containsText(textMenu.frame(), "[ a ]  D-pad select  X add  Square delete"));
    textPress(Cross);
    textPress(Triangle);
    assert(textEffective.itemKeywords == std::vector<std::string>{"a"} && textPersistent.itemKeywords == textEffective.itemKeywords && textSaves == 4);

    Winshipping::Ps4::Input::PadMenuSession colorMenu;
    MenuSettings colorEffective;
    MenuSettings colorPersistent = colorEffective;
    std::chrono::steady_clock::time_point colorNow{};
    unsigned colorSaves{};
    const auto colorStep = [&](std::uint32_t buttons) {
        const auto result = colorMenu.update(buttons, Viewport, colorNow, colorEffective, colorPersistent, [&]() { ++colorSaves; });
        colorNow += std::chrono::milliseconds(20);
        return result;
    };
    const auto colorPress = [&](std::uint32_t buttons) { const auto result = colorStep(buttons); colorStep(0); return result; };
    colorPress(chord);
    colorPress(Down);
    colorPress(Down);
    colorPress(Triangle);
    colorPress(Winshipping::Ps4::Input::PadButton::Up);
    assert(containsText(colorMenu.frame(), "Downed color"));
    const RgbColor originalColor = colorEffective.downedColor;
    assert(colorPress(Cross).changed);
    assert(containsText(colorMenu.frame(), "L/R hue  U/D sat  L1+U/D value  Square preset  X close"));
    assert(colorPress(Winshipping::Ps4::Input::PadButton::Right).changed && colorEffective.downedColor != originalColor);
    const RgbColor changedHue = colorEffective.downedColor;
    assert(colorPress(Down).changed && colorEffective.downedColor != changedHue);
    const RgbColor changedSaturation = colorEffective.downedColor;
    assert(colorPress(Winshipping::Ps4::Input::PadButton::L1 | Down).changed && colorEffective.downedColor != changedSaturation);
    assert(colorPress(Square).changed);
    assert(colorEffective.downedColor == colorPersistent.downedColor && colorEffective.visibleColor == MenuSettings{}.visibleColor && colorEffective.occludedColor == MenuSettings{}.occludedColor && colorSaves == 4);
    assert(colorPress(Cross).changed);
    assert(containsText(colorMenu.frame(), "D-pad move/edit  Triangle focus  X/Square select  Circle back"));
    assert(colorPress(Circle).changed);

    Winshipping::Ps4::Input::PadMenuSession staticMenu;
    staticMenu.setPeriodicRefreshEnabled(false);
    MenuSettings staticEffective;
    MenuSettings staticPersistent = staticEffective;
    const auto staticNow = std::chrono::steady_clock::time_point{};
    assert(staticMenu.openInitially(Viewport, staticNow, staticEffective, staticPersistent));
    const auto initialRevision = staticMenu.frame().revision();
    staticMenu.update(0, Viewport, staticNow + std::chrono::seconds(1), staticEffective, staticPersistent, {});
    assert(staticMenu.frame().revision() == initialRevision);
    staticMenu.setGameAttached(true);
    staticMenu.update(0, Viewport, staticNow + std::chrono::seconds(2), staticEffective, staticPersistent, {});
    assert(staticMenu.frame().revision() > initialRevision);
}
