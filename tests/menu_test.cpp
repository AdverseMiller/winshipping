#include "app/MenuSettings.hpp"
#include "ui/ControlMenu.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
#include <unistd.h>

namespace {

void setKey(Winshipping::Ui::MenuInputState& input, unsigned key, bool down) { input.down[key] = down ? 1 : 0; }

void testDefaultsAndMenu() {
    MenuSettings effective;
    MenuSettings persistent = effective;
    assert(effective.smoothing == 34.0);
    assert(effective.ignoreIsABot && effective.boxes && effective.menuEnabled);
    assert(effective.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Sniper)] == 1.0);
    assert(effective.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Shotgun)] == 9.0);

    Winshipping::Ui::ControlMenu menu;
    Winshipping::Ui::MenuInputState input;
    const OverlayViewport viewport{1280, 720};
    auto now = std::chrono::steady_clock::now();
    unsigned saves{};
    const auto update = [&]() {
        const bool changed = menu.update(input, viewport, now, effective, persistent, [&]() { ++saves; });
        now += std::chrono::milliseconds(20);
        return changed;
    };

    setKey(input, 0xA1, true);
    assert(update() && menu.visible() && !menu.frame().empty());
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(viewport.width) * viewport.height);
    const auto store = [](void* context, int x, int y, std::uint32_t color) { static_cast<std::vector<std::uint32_t>*>(context)->at(static_cast<std::size_t>(y) * 1280 + x) = color; };
    Vancar::Ui::rasterizeUi(menu.frame(), viewport.width, viewport.height, &pixels, store);
    assert(pixels[90 * 1280 + 320] != 0);
    setKey(input, 0xA1, false);
    update();
    setKey(input, 0x09, true);
    assert(update());
    setKey(input, 0x09, false);
    update();
    setKey(input, 0x0D, true);
    assert(update() && !effective.aimEnabled && !persistent.aimEnabled && saves == 1);
    setKey(input, 0x0D, false);
    update();
    setKey(input, 0x09, true);
    assert(update());
    setKey(input, 0x09, false);
    update();
    setKey(input, 0x0D, true);
    assert(update() && effective.aimOutputMode == AimOutputMode::Mouse && persistent.aimOutputMode == AimOutputMode::Mouse && saves == 2);
    setKey(input, 0x0D, false);
    update();

    input.pointerAvailable = true;
    input.pointerX = 700;
    input.pointerY = 150;
    setKey(input, 0x01, true);
    assert(update());
    setKey(input, 0x01, false);
    update();
    input.pointerX = 760;
    input.pointerY = 195;
    setKey(input, 0x01, true);
    assert(update() && !effective.boxes && !persistent.boxes);
    setKey(input, 0x01, false);
    update();
    input.pointerY = 224;
    setKey(input, 0x01, true);
    assert(update() && effective.chams && persistent.chams && !effective.boxes);
    setKey(input, 0x01, false);
    update();
    input.pointerY = 195;
    setKey(input, 0x01, true);
    assert(update() && effective.boxes && !effective.chams);
    setKey(input, 0x01, false);
    update();
    assert(saves == 5);
    setKey(input, 0xA1, true);
    assert(update() && !menu.visible() && menu.frame().empty());

    const std::filesystem::path path = std::filesystem::path("/tmp") / ("winshipping-menu-test-" + std::to_string(getpid()) + ".ini");
    std::string error;
    assert(saveMenuSettingsAtomic(path, persistent, error));
    MenuSettings loaded;
    std::vector<std::string> warnings;
    assert(loadMenuSettings(path, loaded, warnings, error) && warnings.empty());
    assert(!loaded.aimEnabled && loaded.boxes && !loaded.chams);
    assert(loaded.smoothing == 34.0 && loaded.ignoreIsABot);
    assert(loaded.aimOutputMode == AimOutputMode::Mouse && loaded.mouseDegreesPerCount == 0.05);
    assert(loaded.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Sniper)] == 1.0);
    assert(loaded.weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Shotgun)] == 9.0);
    std::filesystem::remove(path);
}

}

int main() {
    testDefaultsAndMenu();
    std::cout << "winshipping menu tests passed\n";
}
