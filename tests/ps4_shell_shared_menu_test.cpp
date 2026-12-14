#include "platform/ps4/display/shell/menu/ShellMenu.h"
#include "platform/ps4/display/shell/ShellMenuPlacement.h"
#include "platform/ps4/input/PadMenuSession.hpp"
#include "platform/ps4/transport/RasterFrame.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

std::filesystem::path defaultMenuSettingsPath() {
    const char *path = std::getenv("WINSHIPPING_SHELL_SHARED_MENU_CONFIG");
    assert(path && *path);
    return path;
}

namespace {

constexpr OverlayViewport Viewport{1920u, 1080u};
constexpr std::uint32_t MenuChord = Winshipping::Ps4::Input::PadButton::Options | Winshipping::Ps4::Input::PadButton::TouchPad;
using Winshipping::Ps4::Input::PadButton::Circle;
using Winshipping::Ps4::Input::PadButton::Cross;
using Winshipping::Ps4::Input::PadButton::Down;
using Winshipping::Ps4::Input::PadButton::Right;
using Winshipping::Ps4::Input::PadButton::Square;
using Winshipping::Ps4::Input::PadButton::Triangle;
using Winshipping::Ps4::Input::PadButton::Up;

bool containsText(const Vancar::Ui::UiDrawList& frame, std::string_view text) {
    for (const auto& command : frame.commands()) {
        if (command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == text) return true;
    }
    return false;
}

std::vector<std::uint8_t> rasterPixels(const Vancar::Ui::UiDrawList& frame, OverlayViewport viewport, std::uint64_t sequence) {
    std::vector<std::uint8_t> wire;
    const std::vector<Winshipping::Overlay::ColoredBox> boxes;
    assert(Winshipping::Ps4::Transport::buildRasterFrame(wire, sequence, viewport, boxes, nullptr, &frame));
    assert(wire.size() >= sizeof(WinshippingPs4RasterHeader));
    WinshippingPs4RasterHeader header{};
    std::memcpy(&header, wire.data(), sizeof(header));
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(viewport.width) * viewport.height * 4u, 0u);
    const auto *source = wire.data() + sizeof(header);
    for (std::uint32_t row = 0; row < header.contentHeight; ++row) {
        const std::size_t destinationOffset = (static_cast<std::size_t>(header.contentY + row) * viewport.width + header.contentX) * 4u;
        std::memcpy(pixels.data() + destinationOffset, source + static_cast<std::size_t>(row) * header.strideBytes, header.strideBytes);
    }
    return pixels;
}

class SharedMenuParity {
  public:
    SharedMenuParity() : persistent_(effective_), actual_(static_cast<std::size_t>(Viewport.width) * Viewport.height * 4u) {
        effective_.overlayRefreshRateHz = 60u;
        persistent_ = effective_;
        reference_.setMaximumOverlayRefreshRateHz(60u);
        reference_.setPeriodicRefreshEnabled(false);
        reference_.setGameAttached(false);
        assert(reference_.openInitially(Viewport, std::chrono::steady_clock::now(), effective_, persistent_));
        assert(shell_menu_create() == 0);
        assert(shell_menu_create() == 0);
        compare();
    }

    ~SharedMenuParity() { shell_menu_destroy(); }

    void step(std::uint32_t buttons) {
        const int changed = shell_menu_input(buttons);
        const auto referenceChange = reference_.update(buttons, Viewport, std::chrono::steady_clock::now(), effective_, persistent_, {});
        assert(changed == static_cast<int>(referenceChange.changed));
        compare();
    }

    void press(std::uint32_t buttons) {
        step(buttons);
        step(0u);
    }

    bool contains(std::string_view text) const { return containsText(reference_.frame(), text); }

    void setMacStatus(const ShellMacStatus& status, std::string state, std::string slots, std::string hits, std::string real, std::string fake) {
        const bool referenceChanged = reference_.setMacHookStatus(std::move(state), std::move(slots), std::move(hits), std::move(real), std::move(fake), Viewport, effective_);
        assert(shell_menu_set_mac_status(&status) == static_cast<int>(referenceChanged));
        compare();
    }

    void setManualStatus(int status, std::string_view label) {
        const bool referenceChanged = reference_.setManualTeleportStatus(status, Viewport, effective_);
        assert(shell_menu_set_manual_teleport_status(status) == static_cast<int>(referenceChanged));
        compare();
        assert(contains(label));
    }

    void setBoatStatus(int status, std::string_view label) {
        const bool referenceChanged = reference_.setBoatProjectileStatus(status, Viewport, effective_);
        assert(shell_menu_set_boat_projectile_status(status) == static_cast<int>(referenceChanged));
        compare();
        assert(contains(label));
    }

    void setNoSweepStatus(int status, std::string_view label) {
        const bool referenceChanged = reference_.setCannonNoSweepStatus(status, Viewport, effective_);
        assert(shell_menu_set_cannon_no_sweep_status(status) == static_cast<int>(referenceChanged));
        compare();
        assert(contains(label));
    }

    bool iterativeModeEnabled() const { return effective_.cannonIterativeTeleport; }
    bool obstacleBypassEnabled() const { return effective_.cannonIgnoreStaticObstacles; }
    bool vehicleTeleportEnabled() const { return effective_.cannonChestTeleport; }
    bool boatProjectileEnabled() const { return effective_.boatChestProjectile; }
    bool cannonNoSweepEnabled() const { return effective_.cannonNoSweepTest; }

    bool visible() const { return reference_.visible(); }

    void comparePlacement() {
        float canvasX = -1.0f;
        float canvasY = -1.0f;
        assert(shell_menu_placement_for_root(1920.0f, 1080.0f, &canvasX, &canvasY));
        assert(canvasX == 0.0f && canvasY == 0.0f);
        bool panelPositionFound = false;
        for (const auto& command : reference_.frame().commands()) {
            if (command.type == Vancar::Ui::UiCommandType::RoundedRectangle && command.x == 580 && command.y == 135 && command.width == 760 && command.height == 610) panelPositionFound = true;
        }
        assert(panelPositionFound);
    }

  private:
    void compare() {
        assert(shell_menu_render_rgba(actual_.data(), actual_.size(), Viewport.width, Viewport.height) == 0);
        assert(shell_menu_refresh_rate_hz() == effective_.overlayRefreshRateHz);
        assert(actual_ == rasterPixels(reference_.frame(), Viewport, sequence_++));
    }

    MenuSettings effective_;
    MenuSettings persistent_;
    Winshipping::Ps4::Input::PadMenuSession reference_;
    std::vector<std::uint8_t> actual_;
    std::uint64_t sequence_{1u};
};

}

int main() {
    assert(shell_menu_refresh_rate_hz() == 60u);
    SharedMenuParity parity;
    assert(parity.visible());
    assert(parity.contains("Waiting"));
    assert(parity.contains("Aim output unavailable on PS4"));
    parity.comparePlacement();
    parity.step(0u);
    parity.press(Down);
    parity.comparePlacement();
    parity.press(Down);
    assert(parity.contains("Player visuals"));
    parity.press(Triangle);
    parity.press(Cross);
    parity.press(Square);
    parity.press(Up);
    assert(parity.contains("Downed color"));
    parity.press(Cross);
    assert(parity.contains("L/R hue  U/D sat  L1+U/D value  Square preset  X close"));
    parity.press(Right);
    parity.press(Cross);
    parity.press(Circle);
    parity.press(MenuChord);
    assert(!parity.visible());
    parity.press(MenuChord);
    assert(parity.visible());
    parity.press(Circle);
    parity.press(Down);
    parity.press(Down);
    parity.press(Down);
    assert(parity.contains("General runtime options"));
    assert(parity.contains("MAC HOOK: OFFLINE"));
    ShellMacStatus macStatus{};
    macStatus.abiVersion = 2;
    macStatus.state = 3;
    macStatus.installedMask = 3;
    const std::uint8_t realMac[]{0x02, 0x12, 0x34, 0x56, 0x78, 0x9a};
    const std::uint8_t fakeMac[]{0x06, 0xab, 0xcd, 0xef, 0x01, 0x23};
    std::memcpy(macStatus.realAddress, realMac, sizeof(realMac));
    std::memcpy(macStatus.replacementAddress, fakeMac, sizeof(fakeMac));
    macStatus.realValid = 1;
    macStatus.replacementValid = 1;
    parity.setMacStatus(macStatus, "MAC HOOK: INSTALLED", "SLOTS: GAME:ON EOS:ON", "HITS: GAME:0 EOS:0", "REAL: 02:12:34:56:78:9A", "FAKE: 06:AB:CD:EF:01:23");
    assert(parity.contains("REAL: 02:12:34:56:78:9A"));
    assert(parity.contains("FAKE: 06:AB:CD:EF:01:23"));
    macStatus.observed = 1;
    macStatus.ebootReplacements = 3;
    macStatus.eosReplacements = 2;
    parity.setMacStatus(macStatus, "MAC HOOK: LOCAL HIT", "SLOTS: GAME:ON EOS:ON", "HITS: GAME:3 EOS:2", "REAL: 02:12:34:56:78:9A", "FAKE: 06:AB:CD:EF:01:23");
    assert(parity.contains("MAC HOOK: LOCAL HIT"));
    assert(parity.contains("HITS: GAME:3 EOS:2"));
    macStatus.state = 0;
    parity.setMacStatus(macStatus, "MAC HOOK: OFFLINE", "SLOTS: GAME:-- EOS:--", "HITS: GAME:-- EOS:--", "REAL: --", "FAKE: --");
    assert(parity.contains("REAL: --"));
    parity.press(Triangle);
    for (unsigned index = 0; index < 5; ++index) parity.press(Down);
    assert(parity.contains("Vehicle chest flight"));
    assert(shell_menu_cannon_chest_teleport() == 0);
    parity.press(Down);
    assert(parity.contains("Iterative TP"));
    assert(!parity.contains("Manual mode"));
    assert(!parity.iterativeModeEnabled());
    parity.press(Cross);
    assert(parity.iterativeModeEnabled());
    assert(!parity.vehicleTeleportEnabled());
    parity.press(Cross);
    assert(!parity.iterativeModeEnabled());
    parity.press(Down);
    assert(parity.contains("Fly speed"));
    parity.press(Down);
    assert(parity.contains("Ignore static walls (test)"));
    parity.press(Cross);
    assert(parity.obstacleBypassEnabled());
    parity.press(Cross);
    assert(!parity.obstacleBypassEnabled());
    parity.press(Up);
    parity.press(Up);
    parity.press(Cross);
    assert(parity.iterativeModeEnabled());
    parity.press(Cross);
    assert(!parity.iterativeModeEnabled());
    parity.press(Up);
    parity.press(Cross);
    assert(parity.vehicleTeleportEnabled());
    assert(shell_menu_cannon_chest_teleport() == 1);
    parity.press(Down);
    assert(parity.contains("Iterative TP"));
    parity.press(Cross);
    assert(parity.iterativeModeEnabled() && shell_menu_cannon_chest_teleport() == 1);
    parity.press(Down);
    parity.press(Down);
    assert(parity.contains("Ignore static walls (test)"));
    parity.press(Cross);
    assert(parity.obstacleBypassEnabled());
    parity.press(Cross);
    assert(!parity.obstacleBypassEnabled());
    parity.press(Up);
    parity.press(Up);
    parity.press(Cross);
    assert(!parity.iterativeModeEnabled());
    parity.press(Down);
    assert(parity.contains("Fly speed"));
    assert(!parity.contains("Snap camera before interact"));
    assert(shell_menu_cannon_flight_speed_centimeters_per_second() == 800);
    parity.press(Down);
    assert(parity.contains("Ignore static walls (test)"));
    parity.press(Cross);
    assert(parity.obstacleBypassEnabled());
    parity.press(Cross);
    assert(!parity.obstacleBypassEnabled());
    parity.press(Down);
    assert(parity.contains("Avoid rare chests"));
    parity.press(Cross);
    assert(shell_menu_avoid_rare_chests() == 1);
    parity.press(Down);
    parity.press(Down);
    assert(parity.contains("Random delay floor"));
    parity.press(Cross);
    parity.press(Up);
    parity.press(Cross);
    assert(shell_menu_teleport_delay_floor_ms() == 100);
    assert(shell_menu_teleport_delay_ceiling_ms() == 100);
    parity.press(Down);
    assert(parity.contains("Random delay ceiling"));
    parity.press(Cross);
    parity.press(Up);
    parity.press(Cross);
    assert(shell_menu_teleport_delay_ceiling_ms() == 200);
    parity.press(Up);
    parity.press(Cross);
    parity.press(Up);
    parity.press(Up);
    parity.press(Cross);
    assert(shell_menu_teleport_delay_floor_ms() == 300);
    assert(shell_menu_teleport_delay_ceiling_ms() == 300);
    parity.press(Down);
    parity.press(Cross);
    parity.press(Down);
    parity.press(Cross);
    assert(shell_menu_teleport_delay_floor_ms() == 200);
    assert(shell_menu_teleport_delay_ceiling_ms() == 200);
    assert(shell_menu_teleport_test_mode() == 0);
    parity.press(Up);
    parity.press(Up);
    parity.press(Cross);
    assert(parity.contains("Avoidance distance"));
    assert(shell_menu_player_avoidance_meters() == 25);
    parity.press(Up);
    parity.press(Up);
    parity.press(Up);
    parity.press(Up);
    parity.press(Up);
    parity.press(Cross);
    assert(shell_menu_cannon_chest_teleport() == 0);
    parity.press(Up);
    assert(parity.contains("60 Hz"));
    parity.press(Cross);
    assert(parity.contains("Overlay refresh rate (1-60 Hz)"));
    parity.press(Winshipping::Ps4::Input::PadButton::Left);
    parity.press(Cross);
    assert(shell_menu_refresh_rate_hz() == 59u);
    parity.press(Cross);
    parity.press(Winshipping::Ps4::Input::PadButton::Left);
    parity.press(Circle);
    assert(shell_menu_refresh_rate_hz() == 59u);
    parity.press(Cross);
    parity.press(Square);
    parity.press(Triangle);
    assert(shell_menu_refresh_rate_hz() == 60u);
    parity.press(Down);
    parity.press(Down);
    parity.press(Down);
    parity.press(Down);
    parity.press(Down);
    assert(parity.contains("Vehicle fly (test)"));
    parity.press(Cross);
    assert(shell_menu_vehicle_fly_debug() == 1 && shell_menu_cannon_chest_teleport() == 0);
    parity.press(Down);
    parity.press(Right);
    assert(shell_menu_cannon_flight_speed_centimeters_per_second() == 850);
    for (int index = 0; index < 49; ++index) parity.press(Right);
    assert(shell_menu_cannon_flight_speed_centimeters_per_second() == 15000);
    parity.press(Right);
    assert(shell_menu_cannon_flight_speed_centimeters_per_second() == 15000);
    parity.press(Up);
    parity.press(Cross);
    assert(shell_menu_vehicle_fly_debug() == 0);
    parity.press(Down);
    assert(parity.contains("Boat chest projectile"));
    parity.press(Cross);
    assert(parity.boatProjectileEnabled());
    parity.setBoatStatus(4, "NO MISSILE");
    parity.setBoatStatus(6, "MOVING MISSILE");
    parity.press(Cross);
    assert(!parity.boatProjectileEnabled());
    parity.press(Down);
    assert(parity.contains("Cannon no-sweep steps (test)"));
    parity.press(Cross);
    assert(parity.cannonNoSweepEnabled());
    parity.setNoSweepStatus(6, "STEPPING");
    parity.setNoSweepStatus(7, "STOPPED 5 M SHORT");
    parity.setNoSweepStatus(10, "DAMAGED");
    parity.press(Cross);
    assert(!parity.cannonNoSweepEnabled());
    shell_menu_destroy();
    assert(shell_menu_input(0u) == -1);
    return 0;
}
