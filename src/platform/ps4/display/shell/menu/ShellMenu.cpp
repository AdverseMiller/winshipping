#include "ShellMenu.h"
#include "ShellMenuConfig.hpp"

#include "platform/ps4/display/shell/runtime/VehicleFlightPlan.hpp"
#include "platform/ps4/input/PadMenuSession.hpp"
#include "ui/UiDrawList.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#ifdef __ORBIS__
#include <orbis/libkernel.h>
#endif

namespace {

constexpr OverlayViewport MenuViewport{1920u, 1080u};
constexpr std::uint16_t MaximumMenuRefreshHz = 60u;

struct MenuState {
    MenuSettings effective;
    MenuSettings persistent;
    Winshipping::Ps4::Shell::ShellMenuConfig config{defaultMenuSettingsPath()};
    Winshipping::Ps4::Input::PadMenuSession menu;
    const Vancar::Ui::UiDrawList* worldDraw{};
    std::uint32_t lastButtons{};
    bool gameAttached{};

    MenuState() {
        effective.overlayRefreshRateHz = MaximumMenuRefreshHz;
        persistent = effective;
    }
};

struct PixelTarget {
    std::uint8_t *pixels;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t previousColor{};
    std::uint32_t rgba{};
    std::uint8_t spanPattern[64]{};
    bool converted{};
};

MenuState *activeMenu;

void logConfig(const char *stage, const MenuState& state, std::size_t warningCount, const std::string& error) {
#ifdef __ORBIS__
    std::string message = "winshipping ShellUI config: ";
    message += stage;
    message += " path=";
    message += state.config.path().string();
    message += " warnings=";
    message += std::to_string(warningCount);
    if (!error.empty()) {
        message += " error=";
        message += error;
    }
    message += '\n';
    sceKernelDebugOutText(0, message.c_str());
#else
    (void)stage;
    (void)state;
    (void)warningCount;
    (void)error;
#endif
}

void markConfigChanged(MenuState& state) { state.config.markChanged(std::chrono::steady_clock::now()); }

void saveConfigIfDue(MenuState& state) {
    const bool wasDirty = state.config.dirty();
    std::string error;
    if (!state.config.saveIfDue(state.persistent, std::chrono::steady_clock::now(), error)) logConfig("save failed", state, 0, error);
    else if (wasDirty && !state.config.dirty()) logConfig("saved", state, 0, {});
}

std::string macAddress(const std::uint8_t* address, bool valid) {
    if (!valid) return "--";
    constexpr char digits[] = "0123456789ABCDEF";
    std::string result;
    result.reserve(17);
    for (unsigned index = 0; index < 6; ++index) {
        if (index) result += ':';
        result += digits[address[index] >> 4u];
        result += digits[address[index] & 0x0fu];
    }
    return result;
}

std::string macHookLabel(const ShellMacStatus& status) {
    if (status.abiVersion != 2) return "MAC HOOK: OFFLINE";
    switch (status.state) {
        case 1: return "MAC HOOK: SCANNING";
        case 2: return "MAC HOOK: PARTIAL";
        case 3: return status.observed ? "MAC HOOK: LOCAL HIT" : "MAC HOOK: INSTALLED";
        case 4: return "MAC ERROR " + std::to_string(status.lastError);
        default: return "MAC HOOK: OFFLINE";
    }
}

std::string macSlotLabel(const ShellMacStatus& status) {
    if (status.abiVersion != 2 || status.state == 0) return "SLOTS: GAME:-- EOS:--";
    return std::string("SLOTS: GAME:") + (status.installedMask & 1u ? "ON" : "OFF") + " EOS:" + (status.installedMask & 2u ? "ON" : "OFF");
}

std::string macHitLabel(const ShellMacStatus& status) {
    if (status.abiVersion != 2 || status.state == 0) return "HITS: GAME:-- EOS:--";
    return "HITS: GAME:" + std::to_string(status.ebootReplacements) + " EOS:" + std::to_string(status.eosReplacements);
}

std::uint8_t channel(std::uint32_t value) { return static_cast<std::uint8_t>((value * 255u + 511u) / 1023u); }

std::uint32_t rgbaPixel(std::uint32_t color) {
    return static_cast<std::uint32_t>(channel((color >> 20u) & 1023u)) | (static_cast<std::uint32_t>(channel((color >> 10u) & 1023u)) << 8u) | (static_cast<std::uint32_t>(channel(color & 1023u)) << 16u) | (((color >> 30u) & 3u) * 85u << 24u);
}

void selectColor(PixelTarget& target, std::uint32_t color) {
    if (!target.converted || target.previousColor != color) {
        target.previousColor = color;
        target.rgba = rgbaPixel(color);
        std::memcpy(target.spanPattern, &target.rgba, sizeof(target.rgba));
        for (std::size_t bytes = sizeof(target.rgba); bytes < sizeof(target.spanPattern); bytes *= 2u) std::memcpy(target.spanPattern + bytes, target.spanPattern, bytes);
        target.converted = true;
    }
}

void emitPixel(void *context, int x, int y, std::uint32_t color) {
    PixelTarget& target = *static_cast<PixelTarget*>(context);
    if (x < 0 || y < 0 || static_cast<std::uint32_t>(x) >= target.width || static_cast<std::uint32_t>(y) >= target.height) return;
    selectColor(target, color);
    std::memcpy(target.pixels + (static_cast<std::size_t>(y) * target.width + static_cast<std::size_t>(x)) * 4u, &target.rgba, sizeof(target.rgba));
}

void emitSpan(void *context, int x, int y, unsigned length, std::uint32_t color) {
    PixelTarget& target = *static_cast<PixelTarget*>(context);
    if (x < 0 || y < 0 || static_cast<std::uint32_t>(x) >= target.width || static_cast<std::uint32_t>(y) >= target.height || length == 0) return;
    selectColor(target, color);
    std::size_t remaining = std::min<std::size_t>(length, target.width - static_cast<std::uint32_t>(x));
    std::uint8_t *destination = target.pixels + (static_cast<std::size_t>(y) * target.width + static_cast<std::size_t>(x)) * 4u;
    while (remaining >= 16u) {
        std::memcpy(destination, target.spanPattern, sizeof(target.spanPattern));
        destination += sizeof(target.spanPattern);
        remaining -= 16u;
    }
    if (remaining) std::memcpy(destination, target.spanPattern, remaining * 4u);
}

}

extern "C" int shell_menu_create(void) {
    if (activeMenu) return 0;
    MenuState *candidate = new(std::nothrow) MenuState;
    if (!candidate) return -1;
    std::vector<std::string> warnings;
    std::string error;
    if (candidate->config.load(candidate->persistent, warnings, error)) {
        candidate->effective = candidate->persistent;
        candidate->effective.cannonChestTeleport = false;
        candidate->effective.vehicleFlyDebug = false;
        candidate->effective.boatChestProjectile = false;
        candidate->effective.cannonNoSweepTest = false;
        logConfig("loaded", *candidate, warnings.size(), {});
    } else logConfig("load failed; using defaults", *candidate, warnings.size(), error);
    candidate->effective.manualChestTeleport = false;
    candidate->menu.setMaximumOverlayRefreshRateHz(MaximumMenuRefreshHz);
    candidate->menu.setPeriodicRefreshEnabled(false);
    candidate->menu.setGameAttached(false);
    if (!candidate->menu.openInitially(MenuViewport, std::chrono::steady_clock::now(), candidate->effective, candidate->persistent) || candidate->menu.frame().empty()) {
        delete candidate;
        return -2;
    }
    activeMenu = candidate;
    return 0;
}

extern "C" void shell_menu_destroy(void) {
    if (!activeMenu) return;
    const bool wasDirty = activeMenu->config.dirty();
    std::string error;
    if (!activeMenu->config.flush(activeMenu->persistent, error)) logConfig("shutdown save failed", *activeMenu, 0, error);
    else if (wasDirty) logConfig("saved on shutdown", *activeMenu, 0, {});
    delete activeMenu;
    activeMenu = nullptr;
}

extern "C" int shell_menu_input_delayed(std::uint32_t buttons, std::uint64_t ageMicroseconds) {
    if (!activeMenu) return -1;
    MenuState& state = *activeMenu;
    state.lastButtons = buttons;
    const auto age = std::chrono::microseconds(std::min<std::uint64_t>(ageMicroseconds, 30000000u));
    const auto result = state.menu.update(buttons, MenuViewport, std::chrono::steady_clock::now() - age, state.effective, state.persistent, [&state]() { markConfigChanged(state); });
    saveConfigIfDue(state);
    return result.changed ? 1 : 0;
}

extern "C" int shell_menu_input(std::uint32_t buttons) { return shell_menu_input_delayed(buttons, 0); }

extern "C" std::uint16_t shell_menu_refresh_rate_hz(void) {
    if (!activeMenu) return MaximumMenuRefreshHz;
    return std::clamp<std::uint16_t>(activeMenu->effective.overlayRefreshRateHz, 1u, MaximumMenuRefreshHz);
}

extern "C" int shell_menu_cannon_chest_teleport(void) { return activeMenu && activeMenu->effective.cannonChestTeleport && !activeMenu->effective.vehicleFlyDebug && !activeMenu->effective.nearbyChestInteractDebug && !activeMenu->effective.vehicleInteractDebug ? 1 : 0; }
extern "C" int shell_menu_player_avoidance_meters(void) { return activeMenu && activeMenu->effective.cannonChestTeleport && activeMenu->effective.chestPlayerAvoidance ? std::clamp(static_cast<int>(std::lround(activeMenu->effective.chestPlayerAvoidanceMeters)), 1, 200) : 0; }
extern "C" int shell_menu_avoid_rare_chests(void) { return activeMenu && activeMenu->effective.cannonChestTeleport && activeMenu->effective.avoidRareChests ? 1 : 0; }
extern "C" int shell_menu_teleport_test_mode(void) { return 0; }
extern "C" int shell_menu_teleport_delay_floor_ms(void) { return activeMenu && activeMenu->effective.cannonChestTeleport ? activeMenu->effective.teleportDelayFloorMs : 0; }
extern "C" int shell_menu_teleport_delay_ceiling_ms(void) { return activeMenu && activeMenu->effective.cannonChestTeleport ? activeMenu->effective.teleportDelayCeilingMs : 0; }
extern "C" int shell_menu_cannon_flight_speed_centimeters_per_second(void) { return activeMenu ? std::clamp(static_cast<int>(std::lround(activeMenu->effective.cannonFlySpeedMetersPerSecond * 100.0)), static_cast<int>(Winshipping::Ps4::Shell::MinimumCannonFlightSpeedCentimetersPerSecond), static_cast<int>(Winshipping::Ps4::Shell::MaximumCannonFlightSpeedCentimetersPerSecond)) : 800; }
extern "C" int shell_menu_vehicle_fly_debug(void) { return activeMenu && activeMenu->effective.vehicleFlyDebug && !activeMenu->effective.cannonChestTeleport ? 1 : 0; }

extern "C" int shell_menu_set_cannon_agent_status(int status) {
    return activeMenu && activeMenu->menu.setCannonAgentStatus(status, MenuViewport, activeMenu->effective) ? 1 : 0;
}

extern "C" int shell_menu_set_manual_teleport_status(int status) {
    return activeMenu && activeMenu->menu.setManualTeleportStatus(status, MenuViewport, activeMenu->effective) ? 1 : 0;
}

extern "C" int shell_menu_set_boat_projectile_status(int status) { return activeMenu && activeMenu->menu.setBoatProjectileStatus(status, MenuViewport, activeMenu->effective) ? 1 : 0; }
extern "C" int shell_menu_set_cannon_no_sweep_status(int status) { return activeMenu && activeMenu->menu.setCannonNoSweepStatus(status, MenuViewport, activeMenu->effective) ? 1 : 0; }

extern "C" int shell_menu_set_mac_status(const ShellMacStatus* status) {
    if (!activeMenu || !status) return 0;
    const bool valid = status->abiVersion == 2 && status->state != 0;
    return activeMenu->menu.setMacHookStatus(macHookLabel(*status), macSlotLabel(*status), macHitLabel(*status), "REAL: " + macAddress(status->realAddress, valid && status->realValid == 1), "FAKE: " + macAddress(status->replacementAddress, valid && status->replacementValid == 1), MenuViewport, activeMenu->effective) ? 1 : 0;
}

extern "C" const void* shell_menu_effective_settings(void) {
    return activeMenu ? &activeMenu->effective : nullptr;
}

extern "C" int shell_menu_set_game_attached(int attached) {
    if (!activeMenu) return -1;
    MenuState& state = *activeMenu;
    if (state.gameAttached == (attached != 0)) return 0;
    state.gameAttached = attached != 0;
    state.menu.setGameAttached(state.gameAttached);
    const auto result = state.menu.update(state.lastButtons, MenuViewport, std::chrono::steady_clock::now(), state.effective, state.persistent, [&state]() { markConfigChanged(state); });
    saveConfigIfDue(state);
    return result.changed ? 1 : 0;
}

extern "C" void shell_menu_set_world_draw_list(const void* drawList) {
    if (activeMenu) activeMenu->worldDraw = static_cast<const Vancar::Ui::UiDrawList*>(drawList);
}

extern "C" int shell_menu_render_rgba(std::uint8_t *pixels, std::size_t length, std::uint32_t width, std::uint32_t height) {
    if (!activeMenu || !pixels || width != MenuViewport.width || height != MenuViewport.height || length < static_cast<std::size_t>(width) * height * 4u) return -1;
    std::memset(pixels, 0, static_cast<std::size_t>(width) * height * 4u);
    PixelTarget target{pixels, width, height};
    if (activeMenu->worldDraw) Vancar::Ui::rasterizeUiWithSpans(*activeMenu->worldDraw, width, height, &target, emitPixel, emitSpan);
    if (activeMenu->menu.visible()) Vancar::Ui::rasterizeUiWithSpans(activeMenu->menu.frame(), width, height, &target, emitPixel, emitSpan);
    return 0;
}
