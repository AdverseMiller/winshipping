#include "platform/ps4/display/shell/menu/ShellMenuConfig.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {

std::string contents(const std::filesystem::path& path) {
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{});
}

}

int main() {
    char directory[] = "/tmp/winshipping-shell-menu-config-XXXXXX";
    assert(mkdtemp(directory));
    const std::filesystem::path path = std::filesystem::path(directory) / "config.ini";
    Winshipping::Ps4::Shell::ShellMenuConfig config(path);
    MenuSettings settings;
    settings.overlayRefreshRateHz = 60;
    std::vector<std::string> warnings;
    std::string error;
    assert(config.load(settings, warnings, error));
    assert(warnings.empty() && error.empty() && settings.overlayRefreshRateHz == 60 && settings.manualChestTeleport);
    assert(!std::filesystem::exists(path) && !config.dirty());

    const auto now = std::chrono::steady_clock::now();
    settings.boxes = false;
    settings.cannonChestTeleport = true;
    settings.boatChestProjectile = true;
    settings.cannonNoSweepTest = true;
    settings.manualChestTeleport = false;
    settings.cannonIterativeTeleport = true;
    settings.cannonIgnoreStaticObstacles = true;
    settings.cannonFlySpeedMetersPerSecond = 12.5;
    settings.nearbyChestInteractDebug = true;
    settings.vehicleInteractDebug = true;
    settings.chestPlayerAvoidance = true;
    settings.avoidRareChests = true;
    settings.chestPlayerAvoidanceMeters = 30;
    settings.teleportDelayFloorMs = 3000;
    settings.teleportDelayCeilingMs = 4000;
    settings.overlayRefreshRateHz = 45;
    config.markChanged(now);
    assert(config.dirty());
    assert(config.saveIfDue(settings, now + std::chrono::milliseconds(499), error));
    assert(config.dirty() && !std::filesystem::exists(path));
    config.markChanged(now + std::chrono::milliseconds(400));
    assert(config.saveIfDue(settings, now + std::chrono::milliseconds(500), error));
    assert(config.dirty() && !std::filesystem::exists(path));
    assert(config.saveIfDue(settings, now + std::chrono::milliseconds(900), error));
    assert(!config.dirty() && std::filesystem::exists(path));
    struct stat metadata{};
    assert(stat(path.c_str(), &metadata) == 0 && (metadata.st_mode & 0777) == 0600);
    MenuSettings loaded;
    loaded.overlayRefreshRateHz = 60;
    assert(config.load(loaded, warnings, error));
    assert(warnings.empty() && !loaded.boxes && loaded.cannonChestTeleport && loaded.boatChestProjectile && loaded.cannonNoSweepTest && !loaded.manualChestTeleport && loaded.cannonIterativeTeleport && loaded.cannonIgnoreStaticObstacles && loaded.cannonFlySpeedMetersPerSecond == 12.5 && loaded.nearbyChestInteractDebug && loaded.vehicleInteractDebug && loaded.avoidRareChests && loaded.chestPlayerAvoidance && loaded.chestPlayerAvoidanceMeters == 30 && loaded.teleportDelayFloorMs == 3000 && loaded.teleportDelayCeilingMs == 4000 && loaded.overlayRefreshRateHz == 45);
    assert(contents(path).find("misc.manual_camera_snap=") == std::string::npos);

    loaded.overlayRefreshRateHz = 360;
    loaded.vehicleFlyDebug = true;
    loaded.cannonFlySpeedMetersPerSecond = 150.0;
    assert(saveMenuSettingsAtomic(path, loaded, error));
    const std::string beforeLoad = contents(path);
    MenuSettings capped;
    capped.overlayRefreshRateHz = 60;
    assert(config.load(capped, warnings, error));
    assert(capped.overlayRefreshRateHz == 60 && capped.vehicleFlyDebug && capped.cannonFlySpeedMetersPerSecond == 150.0 && contents(path) == beforeLoad && !config.dirty());

    {
        std::ofstream invalidSpeed(path, std::ios::trunc);
        invalidSpeed << "misc.cannon_fly_speed_meters_per_second=150.5\n";
    }
    MenuSettings rejectedSpeed;
    warnings.clear();
    assert(loadMenuSettings(path, rejectedSpeed, warnings, error));
    assert(warnings.size() == 1 && rejectedSpeed.cannonFlySpeedMetersPerSecond == 8.0);

    {
        std::ofstream damaged(path, std::ios::trunc);
        damaged << "aim.enabled=false\nmisc.overlay_refresh_hz=\n";
    }
    MenuSettings recovered;
    recovered.overlayRefreshRateHz = 60;
    assert(config.load(recovered, warnings, error));
    assert(warnings.size() == 1 && !recovered.aimEnabled && recovered.overlayRefreshRateHz == 60);

    config.markChanged(now);
    settings.boxes = true;
    assert(config.flush(settings, error));
    assert(!config.dirty());
    assert(contents(path).find("visuals.boxes=true") != std::string::npos);

    {
        std::ofstream invalidDelay(path, std::ios::trunc);
        invalidDelay << "misc.teleport_delay_floor_ms=6000\nmisc.teleport_delay_ceiling_ms=5000\n";
    }
    MenuSettings rejectedDelay;
    warnings.clear();
    assert(loadMenuSettings(path, rejectedDelay, warnings, error));
    assert(warnings.size() == 1 && rejectedDelay.teleportDelayFloorMs == 0 && rejectedDelay.teleportDelayCeilingMs == 0);
    {
        std::ofstream invalidDelay(path, std::ios::trunc);
        invalidDelay << "misc.teleport_delay_floor_ms=10001\nmisc.teleport_delay_ceiling_ms=10000\n";
    }
    warnings.clear();
    assert(loadMenuSettings(path, rejectedDelay, warnings, error));
    assert(warnings.size() == 1 && rejectedDelay.teleportDelayFloorMs == 0 && rejectedDelay.teleportDelayCeilingMs == 10000);

    const std::filesystem::path blocked = std::filesystem::path(directory) / "blocked";
    { std::ofstream file(blocked); }
    Winshipping::Ps4::Shell::ShellMenuConfig failing(blocked / "config.ini");
    failing.markChanged(now);
    assert(!failing.flush(settings, error) && failing.dirty() && !error.empty());
    assert(std::filesystem::remove_all(directory) >= 2);
    return 0;
}
