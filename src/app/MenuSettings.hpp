#pragma once

#include "Unreal.hpp"
#include "Config.hpp"
#include "aim/AimFov.hpp"
#include "overlay/Color.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

enum class AimOutputMode { Memory, Mouse };

struct MenuSettings {
    double smoothing{Config::DefaultSmoothing};
    double headAimRangeMeters{Config::DefaultHeadAimRangeMeters};
    double mouseDegreesPerCount{0.05};
    AimOutputMode aimOutputMode{AimOutputMode::Memory};
    std::optional<double> vehicleSmoothing;
    std::array<std::optional<double>, static_cast<std::size_t>(Unreal::WeaponCategory::Count)> weaponSmoothing{};
    bool shotgunHeadAim{};
    bool aimEnabled{true};
    std::uint8_t aimKey{0x02};
    std::uint16_t aimFovDegrees{Winshipping::Aim::DefaultFovDegrees};
    bool aimFovCircle{};
    bool ignoreDowned{};
    bool llamaMarkers{};
    bool itemOverlayEnabled{};
    bool itemIncludeAmmo{};
    bool itemHideOwnedOrBetter{};
    std::optional<Unreal::ItemRarity> itemMinimumRarity;
    bool itemExcludeSelectedRarityWeapons{};
    double itemMaxDistanceMeters{75.0};
    std::vector<std::string> itemBlacklist;
    std::vector<std::string> itemKeywords;
    bool itemKeywordTracers{};
    bool chestIndicators{};
    bool chestRareOnly{};
    double chestMaxDistanceMeters{100.0};
    bool vendingMachines{};
    std::optional<Unreal::ItemRarity> vendingMinimumRarity;
    double vendingMaxDistanceMeters{150.0};
    bool closestVehicle{};
    Winshipping::World::VehicleTypeMask vehicleTypesEnabled{};
    bool ignoreIsABot{true};
    bool ignoreTeams{};
    bool boxes{true};
    bool skeletons{};
    bool debug{};
    bool debugPossibleChestSites{};
    bool nearbyChestInteractDebug{};
    bool vehicleInteractDebug{};
    bool printActors{};
    bool cannonChestTeleport{};
    bool manualChestTeleport{true};
    bool cannonIterativeTeleport{};
    bool vehicleFlyDebug{};
    bool boatChestProjectile{};
    bool cannonNoSweepTest{};
    bool cannonIgnoreStaticObstacles{};
    double cannonFlySpeedMetersPerSecond{8.0};
    bool avoidRareChests{};
    bool chestPlayerAvoidance{};
    double chestPlayerAvoidanceMeters{25.0};
    std::uint16_t teleportDelayFloorMs{};
    std::uint16_t teleportDelayCeilingMs{};
    bool menuEnabled{true};
    std::uint16_t overlayRefreshRateHz{Config::DefaultOverlayRefreshRateHz};
    RgbColor visibleColor{0, 255, 0};
    RgbColor occludedColor{255, 0, 0};
    RgbColor downedColor{255, 165, 0};

    MenuSettings();
};

std::filesystem::path defaultMenuSettingsPath();
bool loadMenuSettings(const std::filesystem::path& path, MenuSettings& settings, std::vector<std::string>& warnings, std::string& error);
bool saveMenuSettingsAtomic(const std::filesystem::path& path, const MenuSettings& settings, std::string& error);

template <typename T>
bool applyMenuSetting(T& effective, T& persistent, const T& value) {
    if (effective == value && persistent == value) return false;
    effective = value;
    persistent = value;
    return true;
}
