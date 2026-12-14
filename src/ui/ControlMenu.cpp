#include "ui/ControlMenu.hpp"

#include "overlay/Color.hpp"
#include "ui/BitmapFont.hpp"
#include "ui/ControllerTextEntry.hpp"
#include "items/ItemRarityFilter.hpp"
#include "items/ItemBlacklist.hpp"
#include "items/ItemKeywordWhitelist.hpp"
#include "input/AimKey.hpp"
#include "app/RefreshRate.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

namespace Winshipping::Ui {
namespace {

constexpr std::uint8_t VkLeftButton = 0x01;
constexpr std::uint8_t VkBackspace = 0x08;
constexpr std::uint8_t VkTab = 0x09;
constexpr std::uint8_t VkEnter = 0x0D;
constexpr std::uint8_t VkEscape = 0x1B;
constexpr std::uint8_t VkSpace = 0x20;
constexpr std::uint8_t VkHome = 0x24;
constexpr std::uint8_t VkLeft = 0x25;
constexpr std::uint8_t VkUp = 0x26;
constexpr std::uint8_t VkRight = 0x27;
constexpr std::uint8_t VkDown = 0x28;
constexpr std::uint8_t VkLeftShift = 0xA0;
constexpr std::uint8_t VkRightShift = 0xA1;
constexpr std::array<std::string_view, 12> WeaponLabels{"Unknown weapon", "Pistol", "Shotgun", "Rifle", "SMG", "Sniper", "Launcher", "Bow", "Minigun", "Melee", "Utility", "Unarmed"};
constexpr unsigned ShotgunWeaponIndex = static_cast<unsigned>(Unreal::WeaponCategory::Shotgun);
constexpr unsigned ShotgunHeadRow = ShotgunWeaponIndex + 3U;

#ifdef WINSHIPPING_PS4
[[maybe_unused]] std::string_view manualTeleportStatusLabel(int status) {
    switch (status) {
        case WINSHIPPING_MANUAL_OFF: return "OFF";
        case WINSHIPPING_MANUAL_WAIT_MATCH: return "WAIT MATCH";
        case WINSHIPPING_MANUAL_WAIT_AGENT: return "WAIT AGENT";
        case WINSHIPPING_MANUAL_PAUSED_DEBUG: return "PAUSED DEBUG";
        case WINSHIPPING_MANUAL_ENTER_VEHICLE: return "ENTER VEHICLE";
        case WINSHIPPING_MANUAL_NO_CHEST: return "NO CHEST";
        case WINSHIPPING_MANUAL_PLAYER_NEARBY: return "PLAYER NEARBY";
        case WINSHIPPING_MANUAL_PLAYER_DATA: return "PLAYER DATA";
        case WINSHIPPING_MANUAL_WRONG_BUILD: return "WRONG BUILD";
        case WINSHIPPING_MANUAL_UNSUPPORTED_VEHICLE: return "UNSUPPORTED";
        case WINSHIPPING_MANUAL_SEARCHING: return "SEARCHING";
        case WINSHIPPING_MANUAL_ACTIVE: return "ACTIVE";
        case WINSHIPPING_MANUAL_RETRY: return "RETRY";
        case WINSHIPPING_MANUAL_WAIT_DELAY: return "WAIT DELAY";
        case WINSHIPPING_MANUAL_CHEST_CHANGED: return "CHEST CHANGED";
        case WINSHIPPING_MANUAL_BAD_BOUNDS: return "BAD BOUNDS";
        case WINSHIPPING_MANUAL_NO_PARK: return "NO PARK";
        case WINSHIPPING_MANUAL_CALL_BUSY: return "CALL BUSY";
        case WINSHIPPING_MANUAL_CONTEXT_CHANGED: return "CONTEXT CHANGED";
        case WINSHIPPING_MANUAL_GATE_LOST: return "GATE LOST";
        case WINSHIPPING_MANUAL_PAWN_MOVE_REJECTED: return "PAWN MOVE REJECTED";
        case WINSHIPPING_MANUAL_PAWN_MOVE_CORRECTED: return "PAWN MOVE CORRECTED";
        default: return "STATUS UNKNOWN";
    }
}
#endif

unsigned weaponRow(unsigned index) { return index + 2U + (index > ShotgunWeaponIndex ? 1U : 0U); }

unsigned weaponIndex(unsigned row) { return row - 2U - (row > ShotgunHeadRow ? 1U : 0U); }

bool weaponSmoothingRow(unsigned row) { return row >= 2U && row <= WeaponLabels.size() + 2U && row != ShotgunHeadRow; }

std::uint32_t color(std::uint8_t red, std::uint8_t green, std::uint8_t blue) { return rgbToA2R10G10B10({red, green, blue}); }

std::string number(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f", value);
    return buffer;
}

std::string preciseNumber(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.3f", value);
    return buffer;
}

#ifdef WINSHIPPING_PS4
unsigned teleportDelayFloorRow(const MenuSettings& settings) { return 12U + static_cast<unsigned>(settings.chestPlayerAvoidance); }
unsigned iterativeTeleportRow(const MenuSettings&) { return 7U; }
unsigned cannonFlySpeedRow(const MenuSettings&) { return 8U; }
unsigned cannonObstacleBypassRow(const MenuSettings&) { return 9U; }
unsigned rareChestRow(const MenuSettings&) { return 10U; }
unsigned playerAvoidanceRow(const MenuSettings& settings) { return rareChestRow(settings) + 1U; }
unsigned playerAvoidanceDistanceRow(const MenuSettings& settings) { return playerAvoidanceRow(settings) + 1U; }
unsigned vehicleFlyRow(const MenuSettings& settings) { return 10U + (settings.cannonChestTeleport ? 4U + static_cast<unsigned>(settings.chestPlayerAvoidance) : 0U); }
unsigned vehicleFlySpeedRow(const MenuSettings& settings) { return vehicleFlyRow(settings) + 1U; }
unsigned boatProjectileRow(const MenuSettings& settings) { return vehicleFlyRow(settings) + 1U + static_cast<unsigned>(settings.vehicleFlyDebug); }
unsigned cannonNoSweepRow(const MenuSettings& settings) { return boatProjectileRow(settings) + 1U; }
double stepFlightSpeed(double current, int direction) {
    if (!direction) return current;
    const double step = direction > 0 ? (current >= 20.0 ? 5.0 : 0.5) : (current > 20.0 ? 5.0 : 0.5);
    return std::clamp(current + static_cast<double>(direction) * step, 1.0, 150.0);
}

std::optional<std::uint16_t> parseTeleportDelayInput(std::string_view text) {
    if (text.empty()) return std::nullopt;
    std::uint32_t value{};
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || value > 10000) return std::nullopt;
    return static_cast<std::uint16_t>(value);
}
#endif

std::string hexColor(RgbColor value) {
    char buffer[8]{};
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X", value.red, value.green, value.blue);
    return buffer;
}

template <typename T>
bool set(T& effective, T& persistent, const T& value) { return applyMenuSetting(effective, persistent, value); }

enum class AimRow : std::uint8_t { None, Enabled, Key, Fov, FovCircle, Output, Smoothing, MouseDegrees, VehicleOverride, VehicleSmoothing, HeadRange, IgnoreDowned };

struct AimLayout {
    std::array<AimRow, 12> rows{};
    unsigned count{1};
};

AimLayout aimLayout(const MenuSettings& settings) {
    AimLayout layout;
    layout.rows[layout.count++] = AimRow::Enabled;
    if (!settings.aimEnabled) return layout;
    layout.rows[layout.count++] = AimRow::Key;
    layout.rows[layout.count++] = AimRow::Fov;
    layout.rows[layout.count++] = AimRow::FovCircle;
    layout.rows[layout.count++] = AimRow::Output;
    layout.rows[layout.count++] = AimRow::Smoothing;
    if (settings.aimOutputMode == AimOutputMode::Mouse) layout.rows[layout.count++] = AimRow::MouseDegrees;
    layout.rows[layout.count++] = AimRow::VehicleOverride;
    if (settings.vehicleSmoothing) layout.rows[layout.count++] = AimRow::VehicleSmoothing;
    layout.rows[layout.count++] = AimRow::HeadRange;
    layout.rows[layout.count++] = AimRow::IgnoreDowned;
    return layout;
}

constexpr unsigned BlacklistPageSize = 10;
constexpr unsigned KeywordPageSize = 10;
#if defined(WINSHIPPING_PS4)
constexpr bool ChestRarityFilterAvailable = false;
#else
constexpr bool ChestRarityFilterAvailable = true;
#endif
#if defined(WINSHIPPING_LINUX)
constexpr bool InventoryFilterAvailable = true;
#else
constexpr bool InventoryFilterAvailable = false;
#endif

unsigned itemInventoryRow(const MenuSettings& settings) { return InventoryFilterAvailable && settings.itemOverlayEnabled ? 7U : 0U; }

unsigned itemRarityRow(const MenuSettings& settings) { return settings.itemOverlayEnabled ? 7U + static_cast<unsigned>(InventoryFilterAvailable) : 0U; }

unsigned itemExcludeWeaponRow(const MenuSettings& settings) { return settings.itemOverlayEnabled && settings.itemMinimumRarity.has_value() ? 8U + static_cast<unsigned>(InventoryFilterAvailable) : 0U; }

unsigned itemDistanceRow(const MenuSettings& settings) { return settings.itemOverlayEnabled ? 8U + static_cast<unsigned>(InventoryFilterAvailable) + static_cast<unsigned>(settings.itemMinimumRarity.has_value()) : 0U; }

unsigned chestRow(const MenuSettings& settings) { return settings.itemOverlayEnabled ? 9U + static_cast<unsigned>(InventoryFilterAvailable) + static_cast<unsigned>(settings.itemMinimumRarity.has_value()) : 6U; }

unsigned chestDistanceRow(const MenuSettings& settings) { return settings.chestIndicators ? chestRow(settings) + 1U : 0U; }

unsigned chestRareOnlyRow(const MenuSettings& settings) { return ChestRarityFilterAvailable && settings.chestIndicators ? chestRow(settings) + 2U : 0U; }

unsigned vendingRow(const MenuSettings& settings) { return chestRow(settings) + (settings.chestIndicators ? (ChestRarityFilterAvailable ? 3U : 2U) : 1U); }

unsigned vendingRarityRow(const MenuSettings& settings) { return settings.vendingMachines ? vendingRow(settings) + 1U : 0U; }

unsigned vendingDistanceRow(const MenuSettings& settings) { return settings.vendingMachines ? vendingRow(settings) + 2U : 0U; }

unsigned closestVehicleRow(const MenuSettings& settings) { return vendingRow(settings) + (settings.vendingMachines ? 3U : 1U); }

unsigned firstColorRow(const MenuSettings& settings) { return closestVehicleRow(settings) + 1U; }

RgbColor& playerColor(MenuSettings& settings, unsigned index) {
    if (index == 0) return settings.visibleColor;
    if (index == 1) return settings.occludedColor;
    return settings.downedColor;
}

const RgbColor& playerColor(const MenuSettings& settings, unsigned index) {
    if (index == 0) return settings.visibleColor;
    if (index == 1) return settings.occludedColor;
    return settings.downedColor;
}

std::string_view playerColorTitle(unsigned index) {
    constexpr std::array<std::string_view, 3> titles{"VISIBLE COLOR  /  PICK A SHADE", "OCCLUDED COLOR  /  PICK A SHADE", "DOWNED COLOR  /  PICK A SHADE"};
    return titles[std::min(index, 2U)];
}

}

void ControlMenu::setMaximumOverlayRefreshRateHz(std::uint16_t limit) {
    maximumOverlayRefreshRateHz_ = std::clamp(limit, Winshipping::App::MinimumOverlayRefreshRateHz, Winshipping::App::MaximumOverlayRefreshRateHz);
    forceBuild_ = true;
}

#ifdef WINSHIPPING_PS4
bool ControlMenu::setMacHookStatus(std::string status, std::string slots, std::string hits, std::string real, std::string replacement, OverlayViewport viewport, const MenuSettings& settings) {
    if (macHookStatus_ == status && macHookSlots_ == slots && macHookHits_ == hits && realMac_ == real && replacementMac_ == replacement) return false;
    macHookStatus_ = std::move(status);
    macHookSlots_ = std::move(slots);
    macHookHits_ = std::move(hits);
    realMac_ = std::move(real);
    replacementMac_ = std::move(replacement);
    if (!visible_ || tab_ != Tab::Misc) return false;
    build(viewport, settings);
    forceBuild_ = false;
    return true;
}
#endif

unsigned ControlMenu::rowCount(const MenuSettings& settings) const {
    switch (tab_) {
        case Tab::Aim: return aimLayout(settings).count;
        case Tab::Weapons: return settings.aimEnabled ? static_cast<unsigned>(WeaponLabels.size()) + 3U : 2U;
        case Tab::Visuals: return firstColorRow(settings) + 3U;
        case Tab::Vehicles: return 2U + static_cast<unsigned>(Winshipping::World::VehicleCategoryCount);
        case Tab::Blacklist: return 2U + static_cast<unsigned>(std::min<std::size_t>(BlacklistPageSize, settings.itemBlacklist.size() > blacklistPage_ * BlacklistPageSize ? settings.itemBlacklist.size() - blacklistPage_ * BlacklistPageSize : 0));
        case Tab::Misc:
#ifdef WINSHIPPING_PS4
            return 15U + static_cast<unsigned>(settings.vehicleFlyDebug) + (settings.cannonChestTeleport ? 4U + static_cast<unsigned>(settings.chestPlayerAvoidance) : 0U);
#elif defined(WINSHIPPING_LINUX)
            return 9;
#else
            return 6;
#endif
        case Tab::Keywords: return 4U + static_cast<unsigned>(std::min<std::size_t>(KeywordPageSize, settings.itemKeywords.size() > keywordPage_ * KeywordPageSize ? settings.itemKeywords.size() - keywordPage_ * KeywordPageSize : 0));
        case Tab::Count: break;
    }
    return 1;
}

bool ControlMenu::edge(const MenuInputState& input, std::uint8_t key) const { return input.isDown(key) && !previous_.isDown(key); }

bool ControlMenu::repeated(const MenuInputState& input, std::uint8_t key, std::chrono::steady_clock::time_point now) {
    if (!input.isDown(key)) {
        repeatAt_[key] = {};
        return false;
    }
    if (!previous_.isDown(key)) {
        repeatAt_[key] = now + std::chrono::milliseconds(350);
        return true;
    }
    if (repeatAt_[key] != std::chrono::steady_clock::time_point{} && now >= repeatAt_[key]) {
        repeatAt_[key] = now + std::chrono::milliseconds(70);
        return true;
    }
    return false;
}

bool ControlMenu::sliderRow(unsigned row, const MenuSettings& settings) const {
    if (tab_ == Tab::Aim) {
        const auto layout = aimLayout(settings);
        if (row >= layout.count) return false;
        return layout.rows[row] == AimRow::Fov || layout.rows[row] == AimRow::Smoothing || layout.rows[row] == AimRow::MouseDegrees || layout.rows[row] == AimRow::VehicleSmoothing || layout.rows[row] == AimRow::HeadRange;
    }
    if (tab_ == Tab::Weapons) return settings.aimEnabled && weaponSmoothingRow(row);
    if (tab_ == Tab::Visuals) return row == itemDistanceRow(settings) || row == chestDistanceRow(settings) || row == vendingDistanceRow(settings);
#ifdef WINSHIPPING_PS4
    if (tab_ == Tab::Misc) return row == cannonFlySpeedRow(settings) || (settings.cannonChestTeleport && settings.chestPlayerAvoidance && row == playerAvoidanceDistanceRow(settings)) || (settings.vehicleFlyDebug && row == vehicleFlySpeedRow(settings));
#elif defined(WINSHIPPING_LINUX)
    if (tab_ == Tab::Misc) return row == 8;
#endif
    return false;
}

bool ControlMenu::optionalSliderRow(unsigned row) const { return tab_ == Tab::Weapons && weaponSmoothingRow(row); }

bool ControlMenu::changeValue(int direction, bool activate, MenuSettings& effective, MenuSettings& persistent) {
    if (focus_ == 0) return false;
    const auto toggle = [direction](bool& live, bool& saved) { return set(live, saved, direction < 0 ? false : direction > 0 ? true : !live); };
    const auto adjust = [direction](double value) { return std::clamp(std::round((value + direction * 0.5) * 2.0) / 2.0, 1.0, 100.0); };
    if (tab_ == Tab::Aim) {
        const auto layout = aimLayout(effective);
        if (focus_ >= layout.count) return false;
        switch (layout.rows[focus_]) {
            case AimRow::Enabled: return toggle(effective.aimEnabled, persistent.aimEnabled);
            case AimRow::Key: return false;
            case AimRow::Fov: return direction != 0 && set(effective.aimFovDegrees, persistent.aimFovDegrees, static_cast<std::uint16_t>(std::clamp(static_cast<int>(effective.aimFovDegrees) + direction, static_cast<int>(Winshipping::Aim::MinimumFovDegrees), static_cast<int>(Winshipping::Aim::MaximumFovDegrees))));
            case AimRow::FovCircle: return toggle(effective.aimFovCircle, persistent.aimFovCircle);
            case AimRow::Output:
#ifdef WINSHIPPING_LINUX
                return false;
#else
                return set(effective.aimOutputMode, persistent.aimOutputMode, direction < 0 ? AimOutputMode::Memory : direction > 0 ? AimOutputMode::Mouse : effective.aimOutputMode == AimOutputMode::Memory ? AimOutputMode::Mouse : AimOutputMode::Memory);
#endif
            case AimRow::Smoothing: return direction != 0 && set(effective.smoothing, persistent.smoothing, adjust(effective.smoothing));
            case AimRow::MouseDegrees: return direction != 0 && set(effective.mouseDegreesPerCount, persistent.mouseDegreesPerCount, std::clamp(std::round((effective.mouseDegreesPerCount + direction * 0.005) * 1000.0) / 1000.0, 0.001, 0.2));
            case AimRow::VehicleOverride: return set(effective.vehicleSmoothing, persistent.vehicleSmoothing, direction < 0 ? std::optional<double>{} : direction > 0 ? std::optional<double>{effective.vehicleSmoothing.value_or(effective.smoothing)} : effective.vehicleSmoothing ? std::optional<double>{} : std::optional<double>{effective.smoothing});
            case AimRow::VehicleSmoothing: return direction != 0 && set(effective.vehicleSmoothing, persistent.vehicleSmoothing, std::optional<double>{adjust(effective.vehicleSmoothing.value_or(effective.smoothing))});
            case AimRow::HeadRange: return direction != 0 && set(effective.headAimRangeMeters, persistent.headAimRangeMeters, std::clamp(std::round(effective.headAimRangeMeters + direction * 5.0), 0.0, Config::MaximumHeadAimRangeMeters));
            case AimRow::IgnoreDowned: return toggle(effective.ignoreDowned, persistent.ignoreDowned);
            case AimRow::None: return false;
        }
    }
    if (tab_ == Tab::Weapons && focus_ == 1) return toggle(effective.aimEnabled, persistent.aimEnabled);
    if (tab_ == Tab::Weapons && effective.aimEnabled && focus_ == ShotgunHeadRow) return toggle(effective.shotgunHeadAim, persistent.shotgunHeadAim);
    if (tab_ == Tab::Weapons && effective.aimEnabled && weaponSmoothingRow(focus_)) {
        auto& live = effective.weaponSmoothing[weaponIndex(focus_)];
        auto& saved = persistent.weaponSmoothing[weaponIndex(focus_)];
        if (activate && direction == 0) return set(live, saved, live ? std::optional<double>{} : std::optional<double>{effective.smoothing});
        return direction != 0 && set(live, saved, std::optional<double>{adjust(live.value_or(effective.smoothing))});
    }
    if (tab_ == Tab::Visuals) {
        if (focus_ == 1) return toggle(effective.boxes, persistent.boxes);
        if (focus_ == 2) return toggle(effective.ignoreIsABot, persistent.ignoreIsABot);
        if (focus_ == 3) return toggle(effective.skeletons, persistent.skeletons);
        if (focus_ == 4) return toggle(effective.llamaMarkers, persistent.llamaMarkers);
        if (focus_ == 5) return toggle(effective.itemOverlayEnabled, persistent.itemOverlayEnabled);
        if (effective.itemOverlayEnabled && focus_ == 6) return toggle(effective.itemIncludeAmmo, persistent.itemIncludeAmmo);
        if (InventoryFilterAvailable && effective.itemOverlayEnabled && focus_ == itemInventoryRow(effective)) return toggle(effective.itemHideOwnedOrBetter, persistent.itemHideOwnedOrBetter);
        if (focus_ == itemRarityRow(effective)) return set(effective.itemMinimumRarity, persistent.itemMinimumRarity, direction < 0 ? Winshipping::Items::previousMinimumRarity(effective.itemMinimumRarity) : Winshipping::Items::nextMinimumRarity(effective.itemMinimumRarity));
        if (effective.itemOverlayEnabled && effective.itemMinimumRarity && focus_ == itemExcludeWeaponRow(effective)) return toggle(effective.itemExcludeSelectedRarityWeapons, persistent.itemExcludeSelectedRarityWeapons);
        if (focus_ == itemDistanceRow(effective)) return direction != 0 && set(effective.itemMaxDistanceMeters, persistent.itemMaxDistanceMeters, std::clamp(std::round(effective.itemMaxDistanceMeters + direction * 5.0), 0.0, 1000.0));
        if (focus_ == chestRow(effective)) return toggle(effective.chestIndicators, persistent.chestIndicators);
        if (effective.chestIndicators && focus_ == chestDistanceRow(effective)) return direction != 0 && set(effective.chestMaxDistanceMeters, persistent.chestMaxDistanceMeters, std::clamp(std::round(effective.chestMaxDistanceMeters + direction * 5.0), 0.0, 1000.0));
        if (ChestRarityFilterAvailable && effective.chestIndicators && focus_ == chestRareOnlyRow(effective)) return toggle(effective.chestRareOnly, persistent.chestRareOnly);
        if (focus_ == vendingRow(effective)) return toggle(effective.vendingMachines, persistent.vendingMachines);
        if (effective.vendingMachines && focus_ == vendingRarityRow(effective)) return set(effective.vendingMinimumRarity, persistent.vendingMinimumRarity, direction < 0 ? Winshipping::Items::previousMinimumRarity(effective.vendingMinimumRarity) : Winshipping::Items::nextMinimumRarity(effective.vendingMinimumRarity));
        if (effective.vendingMachines && focus_ == vendingDistanceRow(effective)) return direction != 0 && set(effective.vendingMaxDistanceMeters, persistent.vendingMaxDistanceMeters, std::clamp(std::round(effective.vendingMaxDistanceMeters + direction * 5.0), 0.0, 1000.0));
        if (focus_ == closestVehicleRow(effective)) return toggle(effective.closestVehicle, persistent.closestVehicle);
    }
    if (tab_ == Tab::Vehicles) {
        if (focus_ == 1) return toggle(effective.closestVehicle, persistent.closestVehicle);
        const std::size_t index = focus_ - 2;
        if (index >= Winshipping::World::VehicleCategoryCount) return false;
        const auto category = static_cast<Winshipping::World::VehicleCategory>(index);
        const bool enabled = direction < 0 ? false : direction > 0 ? true : !Winshipping::World::vehicleCategoryEnabled(effective.vehicleTypesEnabled, category);
        if (Winshipping::World::vehicleCategoryEnabled(effective.vehicleTypesEnabled, category) == enabled) return false;
        Winshipping::World::setVehicleCategoryEnabled(effective.vehicleTypesEnabled, category, enabled);
        Winshipping::World::setVehicleCategoryEnabled(persistent.vehicleTypesEnabled, category, enabled);
        return true;
    }
    if (tab_ == Tab::Blacklist) {
        const unsigned pageCount = std::max(1U, static_cast<unsigned>((effective.itemBlacklist.size() + BlacklistPageSize - 1) / BlacklistPageSize));
        if (focus_ == 1) {
            if (pageCount <= 1 || (direction == 0 && !activate)) return false;
            blacklistPage_ = (blacklistPage_ + pageCount + (direction < 0 ? pageCount - 1 : 1)) % pageCount;
            focus_ = 1;
            forceBuild_ = true;
            return false;
        }
        if (!activate || direction != 0) return false;
        const std::size_t index = blacklistPage_ * BlacklistPageSize + focus_ - 2;
        if (index >= effective.itemBlacklist.size()) return false;
        const std::string name = effective.itemBlacklist[index];
        const bool removed = Winshipping::Items::removeBlacklistItem(effective.itemBlacklist, name);
        Winshipping::Items::removeBlacklistItem(persistent.itemBlacklist, name);
        if (blacklistPage_ > 0 && blacklistPage_ * BlacklistPageSize >= effective.itemBlacklist.size()) --blacklistPage_;
        focus_ = std::min(focus_, rowCount(effective) - 1);
        return removed;
    }
    if (tab_ == Tab::Keywords) {
        if (focus_ == 1) return toggle(effective.itemKeywordTracers, persistent.itemKeywordTracers);
        if (focus_ == 2) {
            if (activate && direction == 0) { editingKeyword_ = true; invalidKeyword_ = false; keywordBuffer_.clear(); controllerTextIndex_ = 0; forceBuild_ = true; }
            return false;
        }
        const unsigned pageCount = std::max(1U, static_cast<unsigned>((effective.itemKeywords.size() + KeywordPageSize - 1) / KeywordPageSize));
        if (focus_ == 3) {
            if (pageCount <= 1 || (direction == 0 && !activate)) return false;
            keywordPage_ = (keywordPage_ + pageCount + (direction < 0 ? pageCount - 1 : 1)) % pageCount;
            forceBuild_ = true;
            return false;
        }
        if (!activate || direction != 0) return false;
        const std::size_t index = keywordPage_ * KeywordPageSize + focus_ - 4;
        if (index >= effective.itemKeywords.size()) return false;
        const std::string keyword = effective.itemKeywords[index];
        const bool removed = Winshipping::Items::removeItemKeyword(effective.itemKeywords, keyword);
        Winshipping::Items::removeItemKeyword(persistent.itemKeywords, keyword);
        if (keywordPage_ > 0 && keywordPage_ * KeywordPageSize >= effective.itemKeywords.size()) --keywordPage_;
        focus_ = std::min(focus_, rowCount(effective) - 1);
        return removed;
    }
    if (tab_ == Tab::Misc) {
        if (focus_ == 1) return toggle(effective.ignoreTeams, persistent.ignoreTeams);
        if (focus_ == 2) return toggle(effective.debug, persistent.debug);
        if (focus_ == 3) return toggle(effective.printActors, persistent.printActors);
        if (focus_ == 4) return toggle(effective.debugPossibleChestSites, persistent.debugPossibleChestSites);
#ifdef WINSHIPPING_PS4
        if (focus_ == 6) {
            const bool changed = toggle(effective.cannonChestTeleport, persistent.cannonChestTeleport);
            if (effective.cannonChestTeleport) { effective.vehicleFlyDebug = persistent.vehicleFlyDebug = false; effective.boatChestProjectile = persistent.boatChestProjectile = false; effective.cannonNoSweepTest = persistent.cannonNoSweepTest = false; }
            return changed;
        }
        if (focus_ == iterativeTeleportRow(effective)) return toggle(effective.cannonIterativeTeleport, persistent.cannonIterativeTeleport);
        if (focus_ == cannonFlySpeedRow(effective)) return direction != 0 && set(effective.cannonFlySpeedMetersPerSecond, persistent.cannonFlySpeedMetersPerSecond, stepFlightSpeed(effective.cannonFlySpeedMetersPerSecond, direction));
        if (focus_ == cannonObstacleBypassRow(effective)) return toggle(effective.cannonIgnoreStaticObstacles, persistent.cannonIgnoreStaticObstacles);
        if (effective.cannonChestTeleport && focus_ == rareChestRow(effective)) return toggle(effective.avoidRareChests, persistent.avoidRareChests);
        if (effective.cannonChestTeleport && focus_ == playerAvoidanceRow(effective)) return toggle(effective.chestPlayerAvoidance, persistent.chestPlayerAvoidance);
        if (effective.cannonChestTeleport && effective.chestPlayerAvoidance && focus_ == playerAvoidanceDistanceRow(effective)) return direction != 0 && set(effective.chestPlayerAvoidanceMeters, persistent.chestPlayerAvoidanceMeters, std::clamp(std::round(effective.chestPlayerAvoidanceMeters + direction * 5.0), 1.0, 200.0));
        if (focus_ == vehicleFlyRow(effective)) {
            const bool changed = toggle(effective.vehicleFlyDebug, persistent.vehicleFlyDebug);
            if (effective.vehicleFlyDebug) { effective.cannonChestTeleport = persistent.cannonChestTeleport = false; effective.boatChestProjectile = persistent.boatChestProjectile = false; effective.cannonNoSweepTest = persistent.cannonNoSweepTest = false; focus_ = vehicleFlyRow(effective); }
            return changed;
        }
        if (effective.vehicleFlyDebug && focus_ == vehicleFlySpeedRow(effective)) return direction != 0 && set(effective.cannonFlySpeedMetersPerSecond, persistent.cannonFlySpeedMetersPerSecond, stepFlightSpeed(effective.cannonFlySpeedMetersPerSecond, direction));
        if (focus_ == boatProjectileRow(effective)) {
            const bool changed = toggle(effective.boatChestProjectile, persistent.boatChestProjectile);
            if (effective.boatChestProjectile) { effective.cannonChestTeleport = persistent.cannonChestTeleport = false; effective.vehicleFlyDebug = persistent.vehicleFlyDebug = false; effective.cannonNoSweepTest = persistent.cannonNoSweepTest = false; effective.nearbyChestInteractDebug = persistent.nearbyChestInteractDebug = false; effective.vehicleInteractDebug = persistent.vehicleInteractDebug = false; focus_ = boatProjectileRow(effective); }
            return changed;
        }
        if (focus_ == cannonNoSweepRow(effective)) {
            const bool changed = toggle(effective.cannonNoSweepTest, persistent.cannonNoSweepTest);
            if (effective.cannonNoSweepTest) { effective.cannonChestTeleport = persistent.cannonChestTeleport = false; effective.vehicleFlyDebug = persistent.vehicleFlyDebug = false; effective.boatChestProjectile = persistent.boatChestProjectile = false; effective.nearbyChestInteractDebug = persistent.nearbyChestInteractDebug = false; effective.vehicleInteractDebug = persistent.vehicleInteractDebug = false; }
            return changed;
        }
        if (focus_ == rowCount(effective) - 2) {
            const bool changed = toggle(effective.nearbyChestInteractDebug, persistent.nearbyChestInteractDebug);
            if (effective.nearbyChestInteractDebug) { effective.vehicleInteractDebug = persistent.vehicleInteractDebug = false; effective.boatChestProjectile = persistent.boatChestProjectile = false; effective.cannonNoSweepTest = persistent.cannonNoSweepTest = false; }
            return changed;
        }
        if (focus_ == rowCount(effective) - 1) {
            const bool changed = toggle(effective.vehicleInteractDebug, persistent.vehicleInteractDebug);
            if (effective.vehicleInteractDebug) { effective.nearbyChestInteractDebug = persistent.nearbyChestInteractDebug = false; effective.boatChestProjectile = persistent.boatChestProjectile = false; effective.cannonNoSweepTest = persistent.cannonNoSweepTest = false; }
            return changed;
        }
#elif defined(WINSHIPPING_LINUX)
        if (focus_ == 6) { const bool changed = toggle(effective.cannonChestTeleport, persistent.cannonChestTeleport); if (effective.cannonChestTeleport) effective.vehicleFlyDebug = persistent.vehicleFlyDebug = false; return changed; }
        if (focus_ == 7) { const bool changed = toggle(effective.vehicleFlyDebug, persistent.vehicleFlyDebug); if (effective.vehicleFlyDebug) effective.cannonChestTeleport = persistent.cannonChestTeleport = false; return changed; }
        if (focus_ == 8 && direction != 0) return set(effective.cannonFlySpeedMetersPerSecond, persistent.cannonFlySpeedMetersPerSecond, std::clamp(effective.cannonFlySpeedMetersPerSecond + direction * 0.5, 1.0, 150.0));
#endif
    }
    return false;
}

bool ControlMenu::sliderValue(unsigned row, int pointerX, MenuSettings& effective, MenuSettings& persistent) {
    if (row >= controlBounds_.size() || !sliderRow(row, effective)) return false;
    const Rect control = controlBounds_[row];
    if (control.width <= 0) return false;
    const int sliderStart = control.x + (optionalSliderRow(row) ? 32 : 0);
    const int sliderWidth = control.width - (optionalSliderRow(row) ? 32 : 0);
    const double fraction = std::clamp(static_cast<double>(pointerX - sliderStart) / sliderWidth, 0.0, 1.0);
    if (tab_ == Tab::Aim) {
        const auto option = aimLayout(effective).rows[row];
        if (option == AimRow::Fov) return set(effective.aimFovDegrees, persistent.aimFovDegrees, static_cast<std::uint16_t>(Winshipping::Aim::MinimumFovDegrees + std::lround(fraction * (Winshipping::Aim::MaximumFovDegrees - Winshipping::Aim::MinimumFovDegrees))));
        if (option == AimRow::Smoothing) return set(effective.smoothing, persistent.smoothing, std::round((1.0 + fraction * 99.0) * 2.0) / 2.0);
        if (option == AimRow::MouseDegrees) return set(effective.mouseDegreesPerCount, persistent.mouseDegreesPerCount, std::round((0.001 + fraction * 0.199) * 1000.0) / 1000.0);
        if (option == AimRow::VehicleSmoothing) return set(effective.vehicleSmoothing, persistent.vehicleSmoothing, std::optional<double>{std::round((1.0 + fraction * 99.0) * 2.0) / 2.0});
        if (option == AimRow::HeadRange) return set(effective.headAimRangeMeters, persistent.headAimRangeMeters, std::round(fraction * Config::MaximumHeadAimRangeMeters));
    }
    if (tab_ == Tab::Weapons) return set(effective.weaponSmoothing[weaponIndex(row)], persistent.weaponSmoothing[weaponIndex(row)], std::optional<double>{std::round((1.0 + fraction * 99.0) * 2.0) / 2.0});
    if (tab_ == Tab::Visuals && row == itemDistanceRow(effective)) return set(effective.itemMaxDistanceMeters, persistent.itemMaxDistanceMeters, std::round(fraction * 1000.0));
    if (tab_ == Tab::Visuals && row == chestDistanceRow(effective)) return set(effective.chestMaxDistanceMeters, persistent.chestMaxDistanceMeters, std::round(fraction * 1000.0));
    if (tab_ == Tab::Visuals && row == vendingDistanceRow(effective)) return set(effective.vendingMaxDistanceMeters, persistent.vendingMaxDistanceMeters, std::round(fraction * 1000.0));
#ifdef WINSHIPPING_PS4
    if (tab_ == Tab::Misc && row == cannonFlySpeedRow(effective)) return set(effective.cannonFlySpeedMetersPerSecond, persistent.cannonFlySpeedMetersPerSecond, std::clamp(std::round((1.0 + fraction * 149.0) * 2.0) / 2.0, 1.0, 150.0));
    if (tab_ == Tab::Misc && row == vehicleFlySpeedRow(effective) && effective.vehicleFlyDebug) return set(effective.cannonFlySpeedMetersPerSecond, persistent.cannonFlySpeedMetersPerSecond, std::clamp(std::round((1.0 + fraction * 149.0) * 2.0) / 2.0, 1.0, 150.0));
    if (tab_ == Tab::Misc && row == playerAvoidanceDistanceRow(effective) && effective.cannonChestTeleport && effective.chestPlayerAvoidance) return set(effective.chestPlayerAvoidanceMeters, persistent.chestPlayerAvoidanceMeters, std::clamp(std::round(fraction * 200.0), 1.0, 200.0));
#elif defined(WINSHIPPING_LINUX)
    if (tab_ == Tab::Misc && row == 8) return set(effective.cannonFlySpeedMetersPerSecond, persistent.cannonFlySpeedMetersPerSecond, std::clamp(std::round((1.0 + fraction * 149.0) * 2.0) / 2.0, 1.0, 150.0));
#endif
    return false;
}

void ControlMenu::beginRefreshRateEdit(const MenuSettings& settings) {
    editingRefreshRate_ = true;
    replaceRefreshRateOnDigit_ = true;
    invalidRefreshRate_ = false;
    controllerTextIndex_ = 0;
    refreshRateBuffer_ = std::to_string(controllerTextMode_ ? std::clamp(settings.overlayRefreshRateHz, Winshipping::App::MinimumOverlayRefreshRateHz, maximumOverlayRefreshRateHz_) : settings.overlayRefreshRateHz);
    pickerOpen_ = false;
}

bool ControlMenu::moveControllerTextSelection(const MenuInputState& input, std::chrono::steady_clock::time_point now, std::string_view characters) {
    int displacement{};
    const bool left = repeated(input, VkLeft, now);
    const bool right = repeated(input, VkRight, now);
    const bool up = repeated(input, VkUp, now);
    const bool down = repeated(input, VkDown, now);
    if (left) displacement = -1;
    else if (right) displacement = 1;
    else if (up) displacement = characters.size() <= 10 ? -5 : -10;
    else if (down) displacement = characters.size() <= 10 ? 5 : 10;
    if (!displacement) return false;
    controllerTextIndex_ = ControllerTextEntry::move(controllerTextIndex_, displacement, characters);
    return true;
}

bool ControlMenu::handleRefreshRateEdit(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged) {
    if (edge(input, VkEscape)) { editingRefreshRate_ = false; return true; }
    if (controllerTextMode_) {
        if (edge(input, VkEnter) || edge(input, VkTab)) {
            const auto parsed = Winshipping::App::parseOverlayRefreshRateHz(refreshRateBuffer_);
            if (!parsed || *parsed > maximumOverlayRefreshRateHz_) { invalidRefreshRate_ = true; return true; }
            valueChanged = set(effective.overlayRefreshRateHz, persistent.overlayRefreshRateHz, *parsed);
            editingRefreshRate_ = false;
            return true;
        }
        if (edge(input, VkSpace)) {
            refreshRateBuffer_ = std::to_string(maximumOverlayRefreshRateHz_);
            invalidRefreshRate_ = false;
            return true;
        }
        const bool left = repeated(input, VkLeft, now);
        const bool right = repeated(input, VkRight, now);
        const bool up = repeated(input, VkUp, now);
        const bool down = repeated(input, VkDown, now);
        const int step = left ? -1 : right ? 1 : up ? 10 : down ? -10 : 0;
        if (!step) return false;
        const auto current = Winshipping::App::parseOverlayRefreshRateHz(refreshRateBuffer_);
        const int next = std::clamp(static_cast<int>(current.value_or(maximumOverlayRefreshRateHz_)) + step, static_cast<int>(Winshipping::App::MinimumOverlayRefreshRateHz), static_cast<int>(maximumOverlayRefreshRateHz_));
        if (current && next == *current) return false;
        refreshRateBuffer_ = std::to_string(next);
        invalidRefreshRate_ = false;
        return true;
    }
    if (edge(input, VkEnter)) {
        const auto parsed = Winshipping::App::parseOverlayRefreshRateHz(refreshRateBuffer_);
        if (!parsed || *parsed > maximumOverlayRefreshRateHz_) { invalidRefreshRate_ = true; return true; }
        valueChanged = set(effective.overlayRefreshRateHz, persistent.overlayRefreshRateHz, *parsed);
        editingRefreshRate_ = false;
        return true;
    }
    if (edge(input, VkBackspace)) {
        replaceRefreshRateOnDigit_ = false;
        if (!refreshRateBuffer_.empty()) refreshRateBuffer_.pop_back();
        invalidRefreshRate_ = false;
        return true;
    }
    for (unsigned key = '0'; key <= '9'; ++key) {
        const auto digit = static_cast<std::uint8_t>(key);
        if (!edge(input, digit) && !edge(input, static_cast<std::uint8_t>(0x60 + key - '0'))) continue;
        if (replaceRefreshRateOnDigit_) { refreshRateBuffer_.clear(); replaceRefreshRateOnDigit_ = false; }
        if (refreshRateBuffer_.size() < 4) refreshRateBuffer_.push_back(static_cast<char>(key));
        invalidRefreshRate_ = false;
        return true;
    }
    return false;
}

#ifdef WINSHIPPING_PS4
void ControlMenu::beginTeleportDelayEdit(const MenuSettings& settings, bool floor) {
    editingTeleportDelay_ = true;
    editingTeleportDelayFloor_ = floor;
    invalidTeleportDelay_ = false;
    replaceTeleportDelayOnDigit_ = true;
    teleportDelayBuffer_ = std::to_string(floor ? settings.teleportDelayFloorMs : settings.teleportDelayCeilingMs);
    pickerOpen_ = false;
}

bool ControlMenu::handleTeleportDelayEdit(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged) {
    if (edge(input, VkEscape)) { editingTeleportDelay_ = false; return true; }
    if (edge(input, VkEnter) || (controllerTextMode_ && edge(input, VkTab))) {
        const auto parsed = parseTeleportDelayInput(teleportDelayBuffer_);
        if (!parsed) { invalidTeleportDelay_ = true; return true; }
        if (editingTeleportDelayFloor_) {
            valueChanged = set(effective.teleportDelayFloorMs, persistent.teleportDelayFloorMs, *parsed);
            if (*parsed > effective.teleportDelayCeilingMs) valueChanged = set(effective.teleportDelayCeilingMs, persistent.teleportDelayCeilingMs, *parsed) || valueChanged;
        } else {
            valueChanged = set(effective.teleportDelayCeilingMs, persistent.teleportDelayCeilingMs, *parsed);
            if (*parsed < effective.teleportDelayFloorMs) valueChanged = set(effective.teleportDelayFloorMs, persistent.teleportDelayFloorMs, *parsed) || valueChanged;
        }
        editingTeleportDelay_ = false;
        return true;
    }
    if (controllerTextMode_) {
        if (edge(input, VkSpace)) { teleportDelayBuffer_ = "0"; invalidTeleportDelay_ = false; return true; }
        const bool left = repeated(input, VkLeft, now);
        const bool right = !left && repeated(input, VkRight, now);
        const bool up = !left && !right && repeated(input, VkUp, now);
        const bool down = !left && !right && !up && repeated(input, VkDown, now);
        const int step = left ? -1 : right ? 1 : up ? 100 : down ? -100 : 0;
        if (!step) return false;
        const int current = parseTeleportDelayInput(teleportDelayBuffer_).value_or(0);
        const int next = std::clamp(current + step, 0, 10000);
        if (current == next) return false;
        teleportDelayBuffer_ = std::to_string(next);
        invalidTeleportDelay_ = false;
        return true;
    }
    if (edge(input, VkBackspace)) {
        replaceTeleportDelayOnDigit_ = false;
        if (!teleportDelayBuffer_.empty()) teleportDelayBuffer_.pop_back();
        invalidTeleportDelay_ = false;
        return true;
    }
    for (unsigned key = '0'; key <= '9'; ++key) {
        const auto digit = static_cast<std::uint8_t>(key);
        if (!edge(input, digit) && !edge(input, static_cast<std::uint8_t>(0x60 + key - '0'))) continue;
        if (replaceTeleportDelayOnDigit_) { teleportDelayBuffer_.clear(); replaceTeleportDelayOnDigit_ = false; }
        if (teleportDelayBuffer_.size() < 5) teleportDelayBuffer_.push_back(static_cast<char>(key));
        invalidTeleportDelay_ = false;
        return true;
    }
    return false;
}
#endif

bool ControlMenu::handleKeywordEdit(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged) {
    if (edge(input, VkEscape)) { editingKeyword_ = false; return true; }
    if (edge(input, controllerTextMode_ ? VkTab : VkEnter)) {
        if (!Winshipping::Items::addItemKeyword(effective.itemKeywords, keywordBuffer_)) { invalidKeyword_ = true; return true; }
        Winshipping::Items::addItemKeyword(persistent.itemKeywords, keywordBuffer_);
        editingKeyword_ = false;
        invalidKeyword_ = false;
        valueChanged = true;
        return true;
    }
    if (edge(input, controllerTextMode_ ? VkSpace : VkBackspace)) {
        if (!keywordBuffer_.empty()) keywordBuffer_.pop_back();
        invalidKeyword_ = false;
        return true;
    }
    if (controllerTextMode_) {
        if (moveControllerTextSelection(input, now, ControllerTextEntry::KeywordCharacters)) return true;
        if (!edge(input, VkEnter)) return false;
        if (keywordBuffer_.size() < 64) keywordBuffer_.push_back(ControllerTextEntry::KeywordCharacters[controllerTextIndex_]);
        invalidKeyword_ = false;
        return true;
    }
    if (keywordBuffer_.size() >= 64) return false;
    for (unsigned key = 'A'; key <= 'Z'; ++key) {
        if (!edge(input, static_cast<std::uint8_t>(key))) continue;
        keywordBuffer_.push_back(static_cast<char>(input.isDown(VkLeftShift) || input.isDown(VkRightShift) ? key : key + ('a' - 'A')));
        invalidKeyword_ = false;
        return true;
    }
    for (unsigned key = '0'; key <= '9'; ++key) {
        if (!edge(input, static_cast<std::uint8_t>(key)) && !edge(input, static_cast<std::uint8_t>(0x60 + key - '0'))) continue;
        keywordBuffer_.push_back(static_cast<char>(key));
        invalidKeyword_ = false;
        return true;
    }
    if (edge(input, VkSpace)) { keywordBuffer_.push_back(' '); invalidKeyword_ = false; return true; }
    if (edge(input, 0xBD) || edge(input, 0x6D)) { keywordBuffer_.push_back('-'); invalidKeyword_ = false; return true; }
    return false;
}

bool ControlMenu::navigate(const MenuInputState& input, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, bool& valueChanged) {
    bool changed = false;
    valueChanged = false;
    if (editingRefreshRate_) return handleRefreshRateEdit(input, now, effective, persistent, valueChanged);
#ifdef WINSHIPPING_PS4
    if (editingTeleportDelay_) return handleTeleportDelayEdit(input, now, effective, persistent, valueChanged);
#endif
    if (editingKeyword_) return handleKeywordEdit(input, now, effective, persistent, valueChanged);
    if (capturingAimKey_) {
        if (edge(input, VkEscape)) { capturingAimKey_ = false; return true; }
        if (input.isDown(VkRightShift)) return false;
        for (unsigned key = 1; key < input.down.size(); ++key) {
            const auto virtualKey = static_cast<std::uint8_t>(key);
            if (!Winshipping::Input::validAimKey(virtualKey) || !edge(input, virtualKey)) continue;
            valueChanged = set(effective.aimKey, persistent.aimKey, virtualKey);
            capturingAimKey_ = false;
            return true;
        }
        return false;
    }
    if (!input.isDown(VkLeftButton)) {
        pointerDragRow_.reset();
        pointerDragPicker_ = false;
    }
    if (pickerOpen_ && input.pointerAvailable && input.isDown(VkLeftButton) && (edge(input, VkLeftButton) || pointerDragPicker_) && colorPicker_.contains(input.pointerX, input.pointerY)) {
        pointerDragPicker_ = true;
        RgbColor& live = playerColor(effective, editingColorIndex_);
        RgbColor& saved = playerColor(persistent, editingColorIndex_);
        const auto picked = colorPicker_.pick(input.pointerX, input.pointerY, live);
        if (picked.has_value()) valueChanged = set(live, saved, *picked);
        return valueChanged;
    }
    if (controllerTextMode_ && pickerOpen_) {
        if (edge(input, VkEscape) || edge(input, VkEnter)) { pickerOpen_ = false; return true; }
        RgbColor& live = playerColor(effective, editingColorIndex_);
        RgbColor& saved = playerColor(persistent, editingColorIndex_);
        if (edge(input, VkSpace)) {
            valueChanged = set(live, saved, ColorPicker::stepPreset(live, 1));
            colorPicker_.open(live);
            return valueChanged;
        }
        const bool left = repeated(input, VkLeft, now);
        const bool right = !left && repeated(input, VkRight, now);
        const bool up = repeated(input, VkUp, now);
        const bool down = !up && repeated(input, VkDown, now);
        if (left || right || up || down) {
            const int vertical = up ? 1 : down ? -1 : 0;
            valueChanged = set(live, saved, colorPicker_.adjust(live, right ? 1 : left ? -1 : 0, input.isDown(VkLeftShift) ? 0 : vertical, input.isDown(VkLeftShift) ? vertical : 0));
            return valueChanged;
        }
    }
    if (input.pointerAvailable && edge(input, VkLeftButton)) {
        for (unsigned index = 0; index < tabBounds_.size(); ++index) {
            if (!tabBounds_[index].contains(input.pointerX, input.pointerY)) continue;
            const Tab chosen = static_cast<Tab>(index);
            changed = tab_ != chosen || focus_ != 0;
            tab_ = chosen;
            focus_ = 0;
            pickerOpen_ = false;
            return changed;
        }
        for (unsigned row = 1; row < rowCount(effective); ++row) {
            if (!rowBounds_[row].contains(input.pointerX, input.pointerY)) continue;
            changed = focus_ != row;
            focus_ = row;
            lastOptionFocus_[static_cast<unsigned>(tab_)] = row;
            if (tab_ == Tab::Misc && row == 5) { beginRefreshRateEdit(effective); return true; }
#ifdef WINSHIPPING_PS4
            if (tab_ == Tab::Misc && effective.cannonChestTeleport && (row == teleportDelayFloorRow(effective) || row == teleportDelayFloorRow(effective) + 1)) { beginTeleportDelayEdit(effective, row == teleportDelayFloorRow(effective)); return true; }
#endif
            if (tab_ == Tab::Aim && aimLayout(effective).rows[row] == AimRow::Key) {
                if (controllerTextMode_) return changed;
                capturingAimKey_ = true;
                pickerOpen_ = false;
                return true;
            }
            if (tab_ == Tab::Visuals && row >= firstColorRow(effective) && row < firstColorRow(effective) + 3U) {
                const unsigned selectedColor = row - firstColorRow(effective);
                pickerOpen_ = !pickerOpen_ || editingColorIndex_ != selectedColor;
                editingColorIndex_ = selectedColor;
                if (pickerOpen_) colorPicker_.open(playerColor(effective, selectedColor));
                return true;
            }
            pickerOpen_ = false;
            if (controlBounds_[row].contains(input.pointerX, input.pointerY)) {
                if (optionalSliderRow(row) && input.pointerX < controlBounds_[row].x + 32) valueChanged = changeValue(0, true, effective, persistent);
                else if (sliderRow(row, effective)) {
                    pointerDragRow_ = row;
                    valueChanged = sliderValue(row, input.pointerX, effective, persistent);
                } else valueChanged = changeValue(0, true, effective, persistent);
            }
            return changed || valueChanged || forceBuild_;
        }
    }
    if (input.pointerAvailable && input.isDown(VkLeftButton) && pointerDragRow_ && controlBounds_[*pointerDragRow_].contains(input.pointerX, input.pointerY)) valueChanged = sliderValue(*pointerDragRow_, input.pointerX, effective, persistent);
    if (edge(input, VkEscape)) {
        if (pickerOpen_) { pickerOpen_ = false; return true; }
        if (focus_ != 0) { lastOptionFocus_[static_cast<unsigned>(tab_)] = focus_; focus_ = 0; return true; }
    }
    if (edge(input, VkHome)) {
        changed = focus_ != 0 || pickerOpen_;
        if (focus_ != 0) lastOptionFocus_[static_cast<unsigned>(tab_)] = focus_;
        focus_ = 0;
        pickerOpen_ = false;
        return changed;
    }
    if (edge(input, VkTab)) {
        if (focus_ == 0) focus_ = std::clamp(lastOptionFocus_[static_cast<unsigned>(tab_)], 1U, rowCount(effective) - 1U);
        else { lastOptionFocus_[static_cast<unsigned>(tab_)] = focus_; focus_ = 0; }
        pickerOpen_ = false;
        repeatAt_[VkLeft] = {};
        repeatAt_[VkRight] = {};
        return true;
    }
    const bool up = repeated(input, VkUp, now);
    const bool down = !up && repeated(input, VkDown, now);
    if (focus_ == 0) {
        if (up || down) {
            const int count = static_cast<int>(Tab::Count);
            tab_ = static_cast<Tab>((static_cast<int>(tab_) + (up ? -1 : 1) + count) % count);
            pickerOpen_ = false;
            return true;
        }
        return false;
    }
    if (up || down) {
        focus_ = up ? (focus_ == 1 ? rowCount(effective) - 1 : focus_ - 1) : (focus_ + 1 == rowCount(effective) ? 1 : focus_ + 1);
        lastOptionFocus_[static_cast<unsigned>(tab_)] = focus_;
        pickerOpen_ = false;
        changed = true;
    }
    const bool left = repeated(input, VkLeft, now);
    const bool right = !left && repeated(input, VkRight, now);
    if (left || right) {
        if (tab_ == Tab::Misc && focus_ == 5) { beginRefreshRateEdit(effective); return true; }
#ifdef WINSHIPPING_PS4
        if (tab_ == Tab::Misc && effective.cannonChestTeleport && (focus_ == teleportDelayFloorRow(effective) || focus_ == teleportDelayFloorRow(effective) + 1)) { beginTeleportDelayEdit(effective, focus_ == teleportDelayFloorRow(effective)); return true; }
#endif
        if (tab_ == Tab::Aim && aimLayout(effective).rows[focus_] == AimRow::Key) {
            if (controllerTextMode_) return changed;
            capturingAimKey_ = true;
            return true;
        }
        if (tab_ == Tab::Visuals && focus_ >= firstColorRow(effective) && focus_ < firstColorRow(effective) + 3U) {
            RgbColor& live = playerColor(effective, focus_ - firstColorRow(effective));
            RgbColor& saved = playerColor(persistent, focus_ - firstColorRow(effective));
            valueChanged = set(live, saved, ColorPicker::stepPreset(live, left ? -1 : 1));
            if (pickerOpen_) colorPicker_.open(live);
        } else valueChanged = changeValue(left ? -1 : 1, false, effective, persistent);
        changed |= valueChanged;
    }
    const bool enter = edge(input, VkEnter);
    const bool space = edge(input, VkSpace);
    if (enter || space) {
        if (tab_ == Tab::Misc && focus_ == 5) { beginRefreshRateEdit(effective); return true; }
#ifdef WINSHIPPING_PS4
        if (tab_ == Tab::Misc && effective.cannonChestTeleport && (focus_ == teleportDelayFloorRow(effective) || focus_ == teleportDelayFloorRow(effective) + 1)) { beginTeleportDelayEdit(effective, focus_ == teleportDelayFloorRow(effective)); return true; }
#endif
        if (tab_ == Tab::Aim && aimLayout(effective).rows[focus_] == AimRow::Key) {
            if (controllerTextMode_) return changed;
            capturingAimKey_ = true;
            return true;
        }
        if (tab_ == Tab::Visuals && focus_ >= firstColorRow(effective) && focus_ < firstColorRow(effective) + 3U) {
            const unsigned selectedColor = focus_ - firstColorRow(effective);
            pickerOpen_ = !pickerOpen_ || editingColorIndex_ != selectedColor;
            editingColorIndex_ = selectedColor;
            if (pickerOpen_) colorPicker_.open(playerColor(effective, selectedColor));
            return true;
        }
        const int step = sliderRow(focus_, effective) && (!optionalSliderRow(focus_) || space) ? (input.isDown(VkLeftShift) ? -1 : 1) : 0;
        valueChanged |= changeValue(step, step == 0, effective, persistent);
        changed |= valueChanged;
    }
    return changed || forceBuild_;
}

void ControlMenu::drawText(Rect rect, std::string_view value, std::uint32_t foreground, bool centered, std::uint32_t backdrop) {
    if (rect.width <= 0 || rect.height <= 0 || value.empty()) return;
    const int width = std::min(rect.width, Vancar::Ui::bitmapTextWidth(value));
    if (centered) rect.x += std::max(0, (rect.width - width) / 2);
    frame_.addText(rect.x, rect.y, width, rect.height, value, foreground, 0, backdrop);
}

void ControlMenu::drawRow(unsigned index, std::string_view label, std::string_view value, bool selected, bool enabled, bool slider, double fraction, unsigned depth) {
    const Rect row{contentX_ + 12, rowStartY_ + static_cast<int>(index - 1) * rowHeight_, contentWidth_ - 24, rowHeight_ - 2};
    rowBounds_[index] = row;
    const std::uint32_t rowColor = selected ? color(37, 53, 66) : color(25, 34, 45);
    frame_.addRoundedRectangle(row.x, row.y, row.width, row.height, 8, rowColor);
    if (selected) frame_.addFilledRectangle(row.x + 1, row.y + 7, 3, row.height - 14, color(86, 212, 218));
    const Rect control{row.x + row.width - 174, row.y + 3, 163, std::max(1, row.height - 6)};
    controlBounds_[index] = control;
    if (depth) frame_.addFilledRectangle(row.x + 5 + static_cast<int>(depth) * 14, row.y + 9, 2, row.height - 18, color(73, 123, 137));
    drawText({row.x + 16 + static_cast<int>(depth) * 14, row.y + 3, control.x - row.x - 25 - static_cast<int>(depth) * 14, row.height - 4}, label, depth ? color(180, 203, 215) : color(220, 230, 239), false, rowColor);
    if (optionalSliderRow(index)) {
        const std::uint32_t toggleColor = enabled ? color(53, 174, 149) : color(51, 63, 75);
        frame_.addRoundedRectangle(control.x + 3, control.y + 5, 25, control.height - 10, 5, toggleColor);
        drawText({control.x + 3, control.y + 3, 25, control.height - 6}, enabled ? "v" : "+", color(239, 250, 248), true, toggleColor);
    }
    if (slider) {
        const int start = control.x + (optionalSliderRow(index) ? 34 : 5);
        const int width = control.width - (optionalSliderRow(index) ? 40 : 11);
        const int filled = static_cast<int>(std::lround(std::clamp(fraction, 0.0, 1.0) * width));
        const int trackY = row.y + row.height - 5;
        frame_.addRoundedRectangle(start, trackY, width, 3, 1, color(57, 72, 85));
        if (filled > 0) frame_.addRoundedRectangle(start, trackY, filled, 3, 1, color(86, 212, 218));
        frame_.addRoundedRectangle(start + std::clamp(filled - 3, 0, width - 6), trackY - 3, 7, 9, 3, color(224, 248, 250));
        drawText({start, row.y + 3, width, row.height - 4}, value, color(235, 244, 249), true, rowColor);
        return;
    }
    const bool boolean = value == "ON" || value == "OFF";
    if (boolean) {
        const int switchX = control.x + control.width - 52;
        frame_.addRoundedRectangle(switchX, control.y + 3, 47, control.height - 6, 11, enabled ? color(52, 178, 151) : color(62, 75, 88));
        frame_.addRoundedRectangle(switchX + (enabled ? 25 : 4), control.y + 6, 17, control.height - 12, 8, color(242, 249, 250));
    } else {
        frame_.addRoundedRectangle(control.x + 2, control.y + 1, control.width - 4, control.height - 2, 7, color(34, 49, 62));
        drawText({control.x + 7, control.y, control.width - 14, control.height}, value, color(228, 241, 247), true, color(34, 49, 62));
    }
}

void ControlMenu::drawColorRow(unsigned index, std::string_view label, RgbColor value) {
    drawRow(index, label, {}, focus_ == index, true);
    const Rect control = controlBounds_[index];
    frame_.addRoundedRectangle(control.x + 7, control.y + 4, 31, control.height - 8, 5, rgbToA2R10G10B10(value));
    drawText({control.x + 45, control.y + 1, control.width - 54, control.height - 2}, hexColor(value), color(235, 241, 245), true, focus_ == index ? color(37, 53, 66) : color(25, 34, 45));
}

void ControlMenu::build(OverlayViewport viewport, const MenuSettings& settings) {
    frame_.clear();
    rowBounds_.fill({});
    controlBounds_.fill({});
    tabBounds_.fill({});
    if (!viewport) return;
    panelWidth_ = std::min(760, static_cast<int>(viewport.width) - 24);
    panelHeight_ = std::min(610, static_cast<int>(viewport.height) - 24);
    panelX_ = std::max(0, (static_cast<int>(viewport.width) - panelWidth_) / 2);
    panelY_ = std::max(12, (static_cast<int>(viewport.height) - panelHeight_) / 2 - 100);
    const int sidebarWidth = panelWidth_ >= 620 ? 166 : 122;
    contentX_ = panelX_ + sidebarWidth + 8;
    contentWidth_ = panelWidth_ - sidebarWidth - 22;
    rowStartY_ = panelY_ + 119;
    rowHeight_ = std::clamp((panelHeight_ - 165) / static_cast<int>(rowCount(settings) - 1), 23, 36);
    frame_.addScissor(0, 0, static_cast<int>(viewport.width), static_cast<int>(viewport.height));
    frame_.addRoundedRectangle(panelX_ + 5, panelY_ + 7, panelWidth_, panelHeight_, 14, color(3, 8, 14));
    frame_.addRoundedRectangle(panelX_, panelY_, panelWidth_, panelHeight_, 14, color(14, 21, 30));
    frame_.addRoundedRectangle(panelX_ + 1, panelY_ + 1, sidebarWidth, panelHeight_ - 2, 13, color(19, 30, 42));
    frame_.addFilledRectangle(panelX_ + sidebarWidth - 1, panelY_ + 12, 1, panelHeight_ - 24, color(48, 63, 76));
    frame_.addRoundedRectangle(panelX_ + 19, panelY_ + 27, 35, 35, 9, color(63, 191, 193));
    drawText({panelX_ + 29, panelY_ + 34, 20, 21}, "W", color(9, 30, 38), true, color(63, 191, 193));
    drawText({panelX_ + 63, panelY_ + 24, sidebarWidth - 69, 24}, "WIN", color(242, 249, 251), false, color(19, 30, 42));
    drawText({panelX_ + 63, panelY_ + 45, sidebarWidth - 69, 19}, "SHIPPING", color(102, 203, 206), false, color(19, 30, 42));
    frame_.addLine(panelX_ + 18, panelY_ + 80, panelX_ + sidebarWidth - 18, panelY_ + 80, 1, color(47, 67, 79));
    constexpr std::array<std::string_view, 7> labels{"Aim", "Weapons", "Visuals", "Vehicles", "Blacklist", "Misc", "Keywords"};
    constexpr std::array<std::string_view, 7> icons{"+", "*", "o", "v", "x", "#", "*"};
    for (unsigned index = 0; index < labels.size(); ++index) {
        const Rect tab{panelX_ + 12, panelY_ + 101 + static_cast<int>(index) * 51, sidebarWidth - 24, 42};
        tabBounds_[index] = tab;
        const bool active = static_cast<unsigned>(tab_) == index;
        if (active && focus_ == 0) frame_.addRoundedRectangle(tab.x - 2, tab.y - 2, tab.width + 4, tab.height + 4, 9, color(92, 202, 204));
        if (active) frame_.addRoundedRectangle(tab.x, tab.y, tab.width, tab.height, 8, color(37, 74, 81));
        if (active) frame_.addRoundedRectangle(tab.x + 2, tab.y + 9, 3, tab.height - 18, 1, color(94, 219, 219));
        const std::uint32_t tabColor = active ? color(37, 74, 81) : color(19, 30, 42);
        drawText({tab.x + 15, tab.y + 8, 25, 25}, icons[index], active ? color(103, 230, 228) : color(123, 150, 165), true, tabColor);
        drawText({tab.x + 42, tab.y + 8, tab.width - 47, 25}, labels[index], active ? color(241, 251, 252) : color(164, 181, 193), false, tabColor);
    }
    const Rect status{panelX_ + 15, panelY_ + panelHeight_ - 57, sidebarWidth - 30, 31};
    frame_.addRoundedRectangle(status.x, status.y, status.width, status.height, 7, gameAttached_ ? color(29, 80, 64) : color(79, 62, 36));
    frame_.addRoundedRectangle(status.x + 10, status.y + 11, 8, 8, 4, gameAttached_ ? color(86, 224, 157) : color(240, 184, 83));
    drawText({status.x + 24, status.y + 4, status.width - 30, 23}, gameAttached_ ? "Connected" : "Waiting", color(230, 241, 237), false, gameAttached_ ? color(29, 80, 64) : color(79, 62, 36));
    constexpr std::array<std::string_view, 7> titles{"Aim assist", "Weapon tuning", "Player visuals", "Vehicle indicators", "Item blacklist", "Utilities", "Loot keywords"};
    constexpr std::array<std::string_view, 7> subtitles{"Targeting and response", "Smoothing by held weapon", "Players, loot and indicators", "Choose which vehicles the closest marker can show", "Point at a loot icon and press O to hide its item type", "General runtime options", "Matching loot ignores the usual distance limit"};
    const auto currentTab = static_cast<std::size_t>(tab_);
    const std::string_view subtitle = controllerTextMode_ && tab_ == Tab::Blacklist ? "Menu closed: TouchPad+L1+Square hides selected loot" : controllerTextMode_ && tab_ == Tab::Aim ? "Aim output unavailable on PS4" : !settings.aimEnabled && tab_ == Tab::Aim ? "Enable aim assist to configure targeting" : !settings.aimEnabled && tab_ == Tab::Weapons ? "Enable aim assist to tune held weapons" : subtitles[currentTab];
    drawText({contentX_ + 14, panelY_ + 28, contentWidth_ - 28, 28}, titles[currentTab], color(243, 248, 251), false, color(14, 21, 30));
    drawText({contentX_ + 14, panelY_ + 57, contentWidth_ - 28, 22}, subtitle, color(133, 155, 171), false, color(14, 21, 30));
#ifdef WINSHIPPING_PS4
    if (tab_ == Tab::Misc && contentWidth_ >= 520) {
        const Rect macCard{contentX_ + 295, panelY_ + 9, contentWidth_ - 310, 87};
        frame_.addRoundedRectangle(macCard.x, macCard.y, macCard.width, macCard.height, 8, color(27, 40, 53));
        const std::uint32_t macBackdrop = color(27, 40, 53);
        drawText({macCard.x + 9, macCard.y + 1, macCard.width - 18, 17}, macHookStatus_, color(104, 220, 216), false, macBackdrop);
        drawText({macCard.x + 9, macCard.y + 18, macCard.width - 18, 17}, macHookSlots_, color(177, 199, 213), false, macBackdrop);
        drawText({macCard.x + 9, macCard.y + 35, macCard.width - 18, 17}, macHookHits_, color(177, 199, 213), false, macBackdrop);
        drawText({macCard.x + 9, macCard.y + 52, macCard.width - 18, 17}, realMac_, color(177, 199, 213), false, macBackdrop);
        drawText({macCard.x + 9, macCard.y + 69, macCard.width - 18, 17}, replacementMac_, color(225, 235, 241), false, macBackdrop);
    }
#endif
    frame_.addRoundedRectangle(contentX_ + 2, panelY_ + 103, contentWidth_ - 4, panelHeight_ - 153, 11, color(21, 30, 41));
    if (tab_ == Tab::Aim) {
        const auto layout = aimLayout(settings);
        for (unsigned row = 1; row < layout.count; ++row) {
            switch (layout.rows[row]) {
                case AimRow::Enabled: drawRow(row, "Aim assist", settings.aimEnabled ? "ON" : "OFF", focus_ == row, settings.aimEnabled); break;
                case AimRow::Key: drawRow(row, "Aim key", controllerTextMode_ ? "UNAVAILABLE" : Winshipping::Input::aimKeyName(settings.aimKey), focus_ == row, !controllerTextMode_, false, 0.0, 1); break;
                case AimRow::Fov: drawRow(row, "Aim FOV", std::to_string(settings.aimFovDegrees) + " deg", focus_ == row, true, true, static_cast<double>(settings.aimFovDegrees - Winshipping::Aim::MinimumFovDegrees) / (Winshipping::Aim::MaximumFovDegrees - Winshipping::Aim::MinimumFovDegrees), 1); break;
                case AimRow::FovCircle: drawRow(row, "Show FOV circle", settings.aimFovCircle ? "ON" : "OFF", focus_ == row, settings.aimFovCircle, false, 0.0, 1); break;
                case AimRow::Output:
#ifdef WINSHIPPING_LINUX
                    drawRow(row, "Aim output", "MOUSE (X11)", focus_ == row, false, false, 0.0, 1);
#else
                    drawRow(row, "Aim output", settings.aimOutputMode == AimOutputMode::Memory ? "MEMORY" : "MOUSE", focus_ == row, settings.aimOutputMode == AimOutputMode::Mouse, false, 0.0, 1);
#endif
                    break;
                case AimRow::Smoothing: drawRow(row, "Smoothing", number(settings.smoothing), focus_ == row, true, true, (settings.smoothing - 1.0) / 99.0, 1); break;
                case AimRow::MouseDegrees: drawRow(row, "Mouse deg/count", preciseNumber(settings.mouseDegreesPerCount), focus_ == row, true, true, (settings.mouseDegreesPerCount - 0.001) / 0.199, 2); break;
                case AimRow::VehicleOverride: drawRow(row, "Vehicle override", settings.vehicleSmoothing ? "ON" : "OFF", focus_ == row, settings.vehicleSmoothing.has_value(), false, 0.0, 1); break;
                case AimRow::VehicleSmoothing: drawRow(row, "Vehicle smoothing", number(*settings.vehicleSmoothing), focus_ == row, true, true, (*settings.vehicleSmoothing - 1.0) / 99.0, 2); break;
                case AimRow::HeadRange: drawRow(row, "Head aim range", settings.headAimRangeMeters > 0.0 ? number(settings.headAimRangeMeters) + " m" : "OFF", focus_ == row, settings.headAimRangeMeters > 0.0, true, settings.headAimRangeMeters / Config::MaximumHeadAimRangeMeters, 1); break;
                case AimRow::IgnoreDowned: drawRow(row, "Ignore downed", settings.ignoreDowned ? "ON" : "OFF", focus_ == row, settings.ignoreDowned, false, 0.0, 1); break;
                case AimRow::None: break;
            }
        }
    } else if (tab_ == Tab::Weapons) {
        drawRow(1, "Aim assist", settings.aimEnabled ? "ON" : "OFF", focus_ == 1, settings.aimEnabled);
        if (settings.aimEnabled) {
            for (unsigned index = 0; index < WeaponLabels.size(); ++index) {
                const unsigned row = weaponRow(index);
                const auto& value = settings.weaponSmoothing[index];
                drawRow(row, std::string(WeaponLabels[index]) + " smoothing", value ? number(*value) : "OFF", focus_ == row, value.has_value(), true, (value.value_or(1.0) - 1.0) / 99.0, 1);
                if (index == ShotgunWeaponIndex) drawRow(ShotgunHeadRow, "Shotgun head aim", settings.shotgunHeadAim ? "ON" : "OFF", focus_ == ShotgunHeadRow, settings.shotgunHeadAim, false, 0.0, 1);
            }
        }
    } else if (tab_ == Tab::Visuals) {
        drawRow(1, "Player boxes", settings.boxes ? "ON" : "OFF", focus_ == 1, settings.boxes);
        drawRow(2, "Include bots", settings.ignoreIsABot ? "ON" : "OFF", focus_ == 2, settings.ignoreIsABot);
        drawRow(3, "Player skeletons", settings.skeletons ? "ON" : "OFF", focus_ == 3, settings.skeletons);
        drawRow(4, "Llama indicators", settings.llamaMarkers ? "ON" : "OFF", focus_ == 4, settings.llamaMarkers);
        drawRow(5, "Ground loot", settings.itemOverlayEnabled ? "ON" : "OFF", focus_ == 5, settings.itemOverlayEnabled);
        if (settings.itemOverlayEnabled) drawRow(6, "Include ammo", settings.itemIncludeAmmo ? "ON" : "OFF", focus_ == 6, settings.itemIncludeAmmo, false, 0.0, 1);
        if (InventoryFilterAvailable && settings.itemOverlayEnabled) drawRow(itemInventoryRow(settings), "Hide owned or worse loot", settings.itemHideOwnedOrBetter ? "ON" : "OFF", focus_ == itemInventoryRow(settings), settings.itemHideOwnedOrBetter, false, 0.0, 1);
        const unsigned rarityRow = itemRarityRow(settings);
        if (settings.itemOverlayEnabled) drawRow(rarityRow, "Minimum rarity", Winshipping::Items::minimumRarityLabel(settings.itemMinimumRarity), focus_ == rarityRow, settings.itemMinimumRarity.has_value(), false, 0.0, 1);
        if (settings.itemOverlayEnabled && settings.itemMinimumRarity) drawRow(itemExcludeWeaponRow(settings), "Hide weapons at this rarity", settings.itemExcludeSelectedRarityWeapons ? "ON" : "OFF", focus_ == itemExcludeWeaponRow(settings), settings.itemExcludeSelectedRarityWeapons, false, 0.0, 2);
        const unsigned distanceRow = itemDistanceRow(settings);
        if (settings.itemOverlayEnabled) drawRow(distanceRow, "Loot max distance", number(settings.itemMaxDistanceMeters) + " m", focus_ == distanceRow, true, true, settings.itemMaxDistanceMeters / 1000.0, 1);
        const unsigned chestIndex = chestRow(settings);
        drawRow(chestIndex, "Chest indicators", settings.chestIndicators ? "ON" : "OFF", focus_ == chestIndex, settings.chestIndicators);
        if (settings.chestIndicators) drawRow(chestDistanceRow(settings), "Chest max distance", number(settings.chestMaxDistanceMeters) + " m", focus_ == chestDistanceRow(settings), true, true, settings.chestMaxDistanceMeters / 1000.0, 1);
        if (ChestRarityFilterAvailable && settings.chestIndicators) drawRow(chestRareOnlyRow(settings), "Rare chests only", settings.chestRareOnly ? "ON" : "OFF", focus_ == chestRareOnlyRow(settings), settings.chestRareOnly, false, 0.0, 1);
        const unsigned vendingIndex = vendingRow(settings);
        drawRow(vendingIndex, "Vending machines", settings.vendingMachines ? "ON" : "OFF", focus_ == vendingIndex, settings.vendingMachines);
        if (settings.vendingMachines) drawRow(vendingRarityRow(settings), "Minimum rarity", Winshipping::Items::minimumRarityLabel(settings.vendingMinimumRarity), focus_ == vendingRarityRow(settings), settings.vendingMinimumRarity.has_value(), false, 0.0, 1);
        if (settings.vendingMachines) drawRow(vendingDistanceRow(settings), "Vending max distance", number(settings.vendingMaxDistanceMeters) + " m", focus_ == vendingDistanceRow(settings), true, true, settings.vendingMaxDistanceMeters / 1000.0, 1);
        const unsigned vehicleIndex = closestVehicleRow(settings);
        drawRow(vehicleIndex, "Closest vehicle", settings.closestVehicle ? "ON" : "OFF", focus_ == vehicleIndex, settings.closestVehicle);
        drawColorRow(firstColorRow(settings), "Visible color", settings.visibleColor);
        drawColorRow(firstColorRow(settings) + 1U, "Occluded color", settings.occludedColor);
        drawColorRow(firstColorRow(settings) + 2U, "Downed color", settings.downedColor);
        if (pickerOpen_) {
            const int pickerY = panelY_ + 286;
            const int pickerHeight = std::max(160, panelHeight_ - 329);
            colorPicker_.layout(contentX_ + 14, pickerY, contentWidth_ - 28, pickerHeight);
            colorPicker_.draw(frame_, playerColor(settings, editingColorIndex_), playerColorTitle(editingColorIndex_));
        }
    } else if (tab_ == Tab::Vehicles) {
        drawRow(1, "Closest vehicle", settings.closestVehicle ? "ON" : "OFF", focus_ == 1, settings.closestVehicle);
        const auto& labels = Winshipping::World::vehicleCategoryLabels();
        for (unsigned row = 2; row < rowCount(settings); ++row) {
            const auto category = static_cast<Winshipping::World::VehicleCategory>(row - 2);
            const bool enabled = Winshipping::World::vehicleCategoryEnabled(settings.vehicleTypesEnabled, category);
            drawRow(row, labels[row - 2], enabled ? "ON" : "OFF", focus_ == row, enabled, false, 0.0, 1);
        }
    } else if (tab_ == Tab::Blacklist) {
        const unsigned pageCount = std::max(1U, static_cast<unsigned>((settings.itemBlacklist.size() + BlacklistPageSize - 1) / BlacklistPageSize));
        drawRow(1, "Page", std::to_string(blacklistPage_ + 1) + " / " + std::to_string(pageCount), focus_ == 1, pageCount > 1);
        for (unsigned row = 2; row < rowCount(settings); ++row) {
            const std::size_t index = blacklistPage_ * BlacklistPageSize + row - 2;
            drawRow(row, settings.itemBlacklist[index], "REMOVE", focus_ == row, true);
        }
        if (settings.itemBlacklist.empty()) drawText({contentX_ + 35, rowStartY_ + rowHeight_ + 18, contentWidth_ - 70, 34}, "No items blacklisted", color(165, 186, 198), false, color(21, 30, 41));
    } else if (tab_ == Tab::Misc) {
        drawRow(1, "Ignore teams", settings.ignoreTeams ? "ON" : "OFF", focus_ == 1, settings.ignoreTeams);
        drawRow(2, "Debug console", settings.debug ? "ON" : "OFF", focus_ == 2, settings.debug);
        drawRow(3, "Print all actors", settings.printActors ? "ON" : "OFF", focus_ == 3, settings.printActors);
        drawRow(4, "Possible chest sites (debug)", settings.debugPossibleChestSites ? "ON" : "OFF", focus_ == 4, settings.debugPossibleChestSites);
        drawRow(5, "Overlay refresh rate", std::to_string(settings.overlayRefreshRateHz) + " Hz", focus_ == 5, true);
#ifdef WINSHIPPING_PS4
        const std::string_view cannonStatus = !settings.cannonChestTeleport ? "OFF" : cannonAgentStatus_ == 0 ? "ACTIVE" : cannonAgentStatus_ == 1 ? "FLYING" : cannonAgentStatus_ == -3 ? "WRONG BUILD" : cannonAgentStatus_ == -4 ? "WAIT MATCH" : cannonAgentStatus_ == -5 ? "ENTER VEHICLE" : cannonAgentStatus_ == -6 ? "NO CHEST" : cannonAgentStatus_ == -7 ? "WAIT THREAD" : cannonAgentStatus_ == -8 ? "RETRYING" : cannonAgentStatus_ == -10 ? "UPDATE AGENT" : cannonAgentStatus_ == -11 ? "PLAYER NEARBY" : cannonAgentStatus_ == -12 ? "PLAYER DATA" : cannonAgentStatus_ == -13 ? "WAIT DELAY" : cannonAgentStatus_ == -17 ? "NO PHYSICS" : cannonAgentStatus_ == -18 ? "FLIGHT STALLED" : cannonAgentStatus_ == -19 ? "TP BLOCKED" : "AGENT OFFLINE";
        drawRow(6, "Vehicle chest flight", cannonStatus, focus_ == 6, settings.cannonChestTeleport);
        drawRow(iterativeTeleportRow(settings), "Iterative TP", settings.cannonIterativeTeleport ? "ON" : "OFF", focus_ == iterativeTeleportRow(settings), settings.cannonIterativeTeleport, false, 0.0, 1);
        drawRow(cannonFlySpeedRow(settings), "Fly speed", number(settings.cannonFlySpeedMetersPerSecond) + " m/s", focus_ == cannonFlySpeedRow(settings), true, true, (settings.cannonFlySpeedMetersPerSecond - 1.0) / 149.0, 1);
        drawRow(cannonObstacleBypassRow(settings), "Ignore static walls (test)", settings.cannonIgnoreStaticObstacles ? "ON" : "OFF", focus_ == cannonObstacleBypassRow(settings), settings.cannonIgnoreStaticObstacles, false, 0.0, 1);
        if (settings.cannonChestTeleport) drawRow(rareChestRow(settings), "Avoid rare chests", settings.avoidRareChests ? "ON" : "OFF", focus_ == rareChestRow(settings), settings.avoidRareChests, false, 0.0, 1);
        if (settings.cannonChestTeleport) drawRow(playerAvoidanceRow(settings), "Avoid players near chest", settings.chestPlayerAvoidance ? "ON" : "OFF", focus_ == playerAvoidanceRow(settings), settings.chestPlayerAvoidance, false, 0.0, 1);
        if (settings.cannonChestTeleport && settings.chestPlayerAvoidance) drawRow(playerAvoidanceDistanceRow(settings), "Avoidance distance", number(settings.chestPlayerAvoidanceMeters) + " m", focus_ == playerAvoidanceDistanceRow(settings), true, true, settings.chestPlayerAvoidanceMeters / 200.0, 2);
        if (settings.cannonChestTeleport) {
            const unsigned floorRow = teleportDelayFloorRow(settings);
            drawRow(floorRow, "Random delay floor", std::to_string(settings.teleportDelayFloorMs) + " ms", focus_ == floorRow, true, false, 0.0, 1);
            drawRow(floorRow + 1, "Random delay ceiling", std::to_string(settings.teleportDelayCeilingMs) + " ms", focus_ == floorRow + 1, true, false, 0.0, 1);
        }
        const std::string_view flyStatus = !settings.vehicleFlyDebug ? "OFF" : cannonAgentStatus_ == 1 ? "FLYING" : cannonAgentStatus_ == -5 ? "ENTER VEHICLE" : cannonAgentStatus_ == -17 ? "NO PHYSICS" : cannonAgentStatus_ == -18 ? "STALLED" : cannonAgentStatus_ == -19 ? "TP BLOCKED" : cannonAgentStatus_ == -4 ? "WAIT MATCH" : cannonAgentStatus_ == -10 ? "UPDATE AGENT" : "WAIT THREAD";
        drawRow(vehicleFlyRow(settings), "Vehicle fly (test)", flyStatus, focus_ == vehicleFlyRow(settings), settings.vehicleFlyDebug);
        if (settings.vehicleFlyDebug) drawRow(vehicleFlySpeedRow(settings), "Fly speed", number(settings.cannonFlySpeedMetersPerSecond) + " m/s", focus_ == vehicleFlySpeedRow(settings), true, true, (settings.cannonFlySpeedMetersPerSecond - 1.0) / 149.0, 1);
        const std::string_view boatStatus = !settings.boatChestProjectile ? "OFF" : boatProjectileStatus_ == 1 ? "WAIT MATCH" : boatProjectileStatus_ == 2 ? "ENTER BOAT" : boatProjectileStatus_ == 3 ? "NO CHEST" : boatProjectileStatus_ == 4 ? "NO MISSILE" : boatProjectileStatus_ == 5 ? "FIRING" : boatProjectileStatus_ == 6 ? "MOVING MISSILE" : boatProjectileStatus_ == 7 ? "CHEST CHANGED" : boatProjectileStatus_ == 8 ? "UNCONFIRMED" : boatProjectileStatus_ == 9 ? "WRONG BUILD" : boatProjectileStatus_ == 10 ? "AGENT OFFLINE" : "READY";
        drawRow(boatProjectileRow(settings), "Boat chest projectile", boatStatus, focus_ == boatProjectileRow(settings), settings.boatChestProjectile);
        const std::string_view sweepStatus = !settings.cannonNoSweepTest ? "OFF" : cannonNoSweepStatus_ == 1 ? "WAIT MATCH" : cannonNoSweepStatus_ == 2 ? "PUSH CANNON" : cannonNoSweepStatus_ == 3 ? "NO CHEST" : cannonNoSweepStatus_ == 4 ? "WRONG BUILD" : cannonNoSweepStatus_ == 5 ? "AGENT OFFLINE" : cannonNoSweepStatus_ == 6 ? "STEPPING" : cannonNoSweepStatus_ == 7 ? "STOPPED 5 M SHORT" : cannonNoSweepStatus_ == 8 ? "REJECTED" : cannonNoSweepStatus_ == 9 ? "SNAPBACK" : cannonNoSweepStatus_ == 10 ? "DAMAGED" : cannonNoSweepStatus_ == 11 ? "READ ERROR" : cannonNoSweepStatus_ == 12 ? "QUEUE BUSY" : cannonNoSweepStatus_ == 13 ? "STEP LIMIT" : "READY";
        drawRow(cannonNoSweepRow(settings), "Cannon no-sweep steps (test)", sweepStatus, focus_ == cannonNoSweepRow(settings), settings.cannonNoSweepTest);
        drawRow(rowCount(settings) - 2, "Nearby chest interact (debug)", settings.nearbyChestInteractDebug ? "ON" : "OFF", focus_ == rowCount(settings) - 2, settings.nearbyChestInteractDebug);
        drawRow(rowCount(settings) - 1, "Vehicle enter/exit (debug)", settings.vehicleInteractDebug ? "ON" : "OFF", focus_ == rowCount(settings) - 1, settings.vehicleInteractDebug);
#elif defined(WINSHIPPING_LINUX)
        const auto flightStatus = [this](bool enabled) -> std::string_view { if (!enabled) return "OFF"; if (cannonAgentStatus_ == 1) return "FLYING"; if (cannonAgentStatus_ == -5) return "ENTER VEHICLE"; if (cannonAgentStatus_ == -6) return "NO CHEST"; if (cannonAgentStatus_ == -17) return "NO PHYSICS"; if (cannonAgentStatus_ == -18) return "STALLED"; if (cannonAgentStatus_ == -4) return "WAIT MATCH"; return "CALL FAILED"; };
        drawRow(6, "Vehicle chest flight", flightStatus(settings.cannonChestTeleport), focus_ == 6, settings.cannonChestTeleport);
        drawRow(7, "Vehicle fly (test)", flightStatus(settings.vehicleFlyDebug), focus_ == 7, settings.vehicleFlyDebug);
        drawRow(8, "Fly speed", number(settings.cannonFlySpeedMetersPerSecond) + " m/s", focus_ == 8, true, true, (settings.cannonFlySpeedMetersPerSecond - 1.0) / 149.0, 1);
#endif
    } else if (tab_ == Tab::Keywords) {
        drawRow(1, "Keyword tracer lines", settings.itemKeywordTracers ? "ON" : "OFF", focus_ == 1, settings.itemKeywordTracers);
        drawRow(2, "Add keyword", "TYPE", focus_ == 2, true);
        const unsigned pageCount = std::max(1U, static_cast<unsigned>((settings.itemKeywords.size() + KeywordPageSize - 1) / KeywordPageSize));
        drawRow(3, "Page", std::to_string(keywordPage_ + 1) + " / " + std::to_string(pageCount), focus_ == 3, pageCount > 1);
        for (unsigned row = 4; row < rowCount(settings); ++row) {
            const std::size_t index = keywordPage_ * KeywordPageSize + row - 4;
            drawRow(row, settings.itemKeywords[index], "REMOVE", focus_ == row, true);
        }
        if (settings.itemKeywords.empty()) drawText({contentX_ + 35, rowStartY_ + 3 * rowHeight_ + 16, contentWidth_ - 70, 34}, "No keywords added", color(165, 186, 198), false, color(21, 30, 41));
    }
    const int footerY = panelY_ + panelHeight_ - 37;
    frame_.addLine(contentX_ + 12, footerY - 7, contentX_ + contentWidth_ - 12, footerY - 7, 1, color(49, 66, 78));
    drawText({contentX_ + 15, footerY, contentWidth_ - 30, 22}, controllerTextMode_ && pickerOpen_ ? "L/R hue  U/D sat  L1+U/D value  Square preset  X close" : controllerTextMode_ ? "D-pad move/edit  Triangle focus  X/Square select  Circle back" : "Up/Down browse   Left/Right edit   Tab switch   Enter/Space", color(128, 151, 166), false, color(14, 21, 30));
    if (capturingAimKey_) {
        const Rect prompt{contentX_ + 42, panelY_ + panelHeight_ / 2 - 64, contentWidth_ - 84, 128};
        frame_.addRoundedRectangle(prompt.x + 4, prompt.y + 5, prompt.width, prompt.height, 12, color(4, 10, 17));
        frame_.addRoundedRectangle(prompt.x, prompt.y, prompt.width, prompt.height, 12, color(29, 52, 66));
        frame_.addRoundedRectangle(prompt.x + 2, prompt.y + 2, prompt.width - 4, prompt.height - 4, 10, color(20, 34, 46));
        drawText({prompt.x + 16, prompt.y + 23, prompt.width - 32, 31}, "Press an aim key or mouse button", color(234, 247, 250), true, color(20, 34, 46));
        drawText({prompt.x + 16, prompt.y + 70, prompt.width - 32, 25}, "Esc cancels  /  Right Shift reserved", color(150, 192, 203), true, color(20, 34, 46));
    }
    if (editingRefreshRate_) {
        const Rect prompt{contentX_ + 42, panelY_ + panelHeight_ / 2 - 76, contentWidth_ - 84, 152};
        frame_.addRoundedRectangle(prompt.x + 4, prompt.y + 5, prompt.width, prompt.height, 12, color(4, 10, 17));
        frame_.addRoundedRectangle(prompt.x, prompt.y, prompt.width, prompt.height, 12, color(29, 52, 66));
        frame_.addRoundedRectangle(prompt.x + 2, prompt.y + 2, prompt.width - 4, prompt.height - 4, 10, color(20, 34, 46));
        const std::string range = "1-" + std::to_string(maximumOverlayRefreshRateHz_) + " Hz";
        const std::string title = maximumOverlayRefreshRateHz_ == Winshipping::App::MaximumOverlayRefreshRateHz ? "Overlay refresh rate (Hz)" : "Overlay refresh rate (" + range + ")";
        drawText({prompt.x + 16, prompt.y + 15, prompt.width - 32, 27}, title, color(234, 247, 250), true, color(20, 34, 46));
        const Rect field{prompt.x + 60, prompt.y + 52, prompt.width - 120, 37};
        frame_.addRoundedRectangle(field.x, field.y, field.width, field.height, 7, invalidRefreshRate_ ? color(125, 57, 53) : color(43, 79, 89));
        drawText({field.x + 8, field.y + 4, field.width - 16, field.height - 8}, refreshRateBuffer_ + "|", color(242, 249, 251), true, invalidRefreshRate_ ? color(125, 57, 53) : color(43, 79, 89));
        if (controllerTextMode_) {
            drawText({prompt.x + 16, prompt.y + 98, prompt.width - 32, 19}, "D-pad L/R: 1 Hz   U/D: 10 Hz", color(150, 192, 203), true, color(20, 34, 46));
            drawText({prompt.x + 16, prompt.y + 121, prompt.width - 32, 19}, "X/Triangle save   Square max   Circle cancel", color(150, 192, 203), true, color(20, 34, 46));
        } else drawText({prompt.x + 16, prompt.y + 100, prompt.width - 32, 19}, invalidRefreshRate_ ? "Enter a value from 1 to " + std::to_string(maximumOverlayRefreshRateHz_) + " Hz" : "Type " + range + "  /  Enter saves  /  Esc cancels", invalidRefreshRate_ ? color(255, 181, 168) : color(150, 192, 203), true, color(20, 34, 46));
    }
#ifdef WINSHIPPING_PS4
    if (editingTeleportDelay_) {
        const Rect prompt{contentX_ + 42, panelY_ + panelHeight_ / 2 - 76, contentWidth_ - 84, 152};
        frame_.addRoundedRectangle(prompt.x + 4, prompt.y + 5, prompt.width, prompt.height, 12, color(4, 10, 17));
        frame_.addRoundedRectangle(prompt.x, prompt.y, prompt.width, prompt.height, 12, color(29, 52, 66));
        frame_.addRoundedRectangle(prompt.x + 2, prompt.y + 2, prompt.width - 4, prompt.height - 4, 10, color(20, 34, 46));
        drawText({prompt.x + 16, prompt.y + 15, prompt.width - 32, 27}, editingTeleportDelayFloor_ ? "Random delay floor (ms)" : "Random delay ceiling (ms)", color(234, 247, 250), true, color(20, 34, 46));
        const Rect field{prompt.x + 60, prompt.y + 52, prompt.width - 120, 37};
        frame_.addRoundedRectangle(field.x, field.y, field.width, field.height, 7, invalidTeleportDelay_ ? color(125, 57, 53) : color(43, 79, 89));
        drawText({field.x + 8, field.y + 4, field.width - 16, field.height - 8}, teleportDelayBuffer_ + "|", color(242, 249, 251), true, invalidTeleportDelay_ ? color(125, 57, 53) : color(43, 79, 89));
        const std::string limits = "0-10000 ms; the other bound follows when needed";
        drawText({prompt.x + 16, prompt.y + 100, prompt.width - 32, 19}, limits, invalidTeleportDelay_ ? color(255, 181, 168) : color(150, 192, 203), true, color(20, 34, 46));
        drawText({prompt.x + 16, prompt.y + 121, prompt.width - 32, 19}, controllerTextMode_ ? "D-pad L/R: 1  U/D: 100  X/Triangle save  Circle cancel" : "Type milliseconds  /  Enter saves  /  Esc cancels", color(150, 192, 203), true, color(20, 34, 46));
    }
#endif
    if (editingKeyword_) {
        const Rect prompt{contentX_ + 42, panelY_ + panelHeight_ / 2 - 76, contentWidth_ - 84, 152};
        frame_.addRoundedRectangle(prompt.x + 4, prompt.y + 5, prompt.width, prompt.height, 12, color(4, 10, 17));
        frame_.addRoundedRectangle(prompt.x, prompt.y, prompt.width, prompt.height, 12, color(29, 52, 66));
        frame_.addRoundedRectangle(prompt.x + 2, prompt.y + 2, prompt.width - 4, prompt.height - 4, 10, color(20, 34, 46));
        drawText({prompt.x + 16, prompt.y + 15, prompt.width - 32, 27}, "Ground item keyword", color(234, 247, 250), true, color(20, 34, 46));
        const Rect field{prompt.x + 25, prompt.y + 52, prompt.width - 50, 37};
        frame_.addRoundedRectangle(field.x, field.y, field.width, field.height, 7, invalidKeyword_ ? color(125, 57, 53) : color(43, 79, 89));
        drawText({field.x + 8, field.y + 4, field.width - 16, field.height - 8}, keywordBuffer_ + "|", color(242, 249, 251), false, invalidKeyword_ ? color(125, 57, 53) : color(43, 79, 89));
        if (controllerTextMode_) {
            const char selectedChar = ControllerTextEntry::KeywordCharacters[controllerTextIndex_];
            const std::string selected = std::string("[ ") + (selectedChar == ' ' ? "SPACE" : std::string(1, selectedChar)) + " ]  D-pad select  X add  Square delete";
            drawText({prompt.x + 16, prompt.y + 98, prompt.width - 32, 19}, selected, color(150, 192, 203), true, color(20, 34, 46));
            drawText({prompt.x + 16, prompt.y + 121, prompt.width - 32, 19}, invalidKeyword_ ? "Empty, duplicate or full" : "Triangle saves  /  Circle cancels", invalidKeyword_ ? color(255, 181, 168) : color(150, 192, 203), true, color(20, 34, 46));
        } else drawText({prompt.x + 16, prompt.y + 100, prompt.width - 32, 19}, invalidKeyword_ ? "Empty, duplicate or too many keywords" : "Type a word  /  Enter saves  /  Esc cancels", invalidKeyword_ ? color(255, 181, 168) : color(150, 192, 203), true, color(20, 34, 46));
    }
}

bool ControlMenu::update(const MenuInputState& input, OverlayViewport viewport, std::chrono::steady_clock::time_point now, MenuSettings& effective, MenuSettings& persistent, const PersistCallback& persist) {
    if (controllerTextMode_ != input.controllerText) {
        controllerTextMode_ = input.controllerText;
        if (controllerTextMode_) capturingAimKey_ = false;
        forceBuild_ = true;
    }
    const bool shift = input.isDown(VkRightShift);
    const bool visibilityChanged = shift && !previousShift_ && !capturingAimKey_ && !editingRefreshRate_ && !editingTeleportDelay_ && !editingKeyword_;
    if (visibilityChanged) {
        visible_ = !visible_;
        forceBuild_ = true;
        pointerDragRow_.reset();
        if (!visible_) frame_.clear();
    }
    previousShift_ = shift;
    bool navigationChanged{};
    bool valueChanged{};
    if (visible_) {
        if (tab_ == Tab::Blacklist) {
            const unsigned pageCount = std::max(1U, static_cast<unsigned>((effective.itemBlacklist.size() + BlacklistPageSize - 1) / BlacklistPageSize));
            blacklistPage_ = std::min(blacklistPage_, pageCount - 1);
            focus_ = std::min(focus_, rowCount(effective) - 1);
        }
        if (tab_ == Tab::Keywords) {
            const unsigned pageCount = std::max(1U, static_cast<unsigned>((effective.itemKeywords.size() + KeywordPageSize - 1) / KeywordPageSize));
            keywordPage_ = std::min(keywordPage_, pageCount - 1);
            focus_ = std::min(focus_, rowCount(effective) - 1);
        }
        navigationChanged = navigate(input, now, effective, persistent, valueChanged);
        if (valueChanged && persist) persist();
        if (forceBuild_ || navigationChanged || (periodicRefreshEnabled_ && now >= nextBuild_)) {
            build(viewport, effective);
            nextBuild_ = now + std::chrono::milliseconds(200);
            forceBuild_ = false;
        }
    }
    previous_ = input;
    return visibilityChanged || navigationChanged || valueChanged;
}

}
