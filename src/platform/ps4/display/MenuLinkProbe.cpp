#include "app/MenuSettings.hpp"
#include "platform/ps4/input/PadMenuSession.hpp"
#include "ui/ControlMenu.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>

extern "C" {
const char *g_pluginName = "winshipping_menu_link_probe";
const char *g_pluginDesc = "PS4 shared menu C++ link probe";
const char *g_pluginAuth = "Winshipping";
std::uint32_t g_pluginVersion = 0x00000100;

int module_start(std::size_t args, const void *argp) {
    (void)args;
    (void)argp;
    MenuSettings effective;
    MenuSettings persistent;
    Winshipping::Ps4::Input::PadMenuSession menu;
    menu.update(Winshipping::Ps4::Input::PadButton::Options | Winshipping::Ps4::Input::PadButton::TouchPad, {1280, 720}, std::chrono::steady_clock::now(), effective, persistent, {});
    return menu.visible() && !menu.frame().empty() ? 0 : -1;
}

int module_stop(std::size_t args, const void *argp) {
    (void)args;
    (void)argp;
    return 0;
}
}
