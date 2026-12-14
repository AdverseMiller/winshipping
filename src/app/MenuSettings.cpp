#include "app/MenuSettings.hpp"
#include "math/Finite.hpp"
#include "items/ItemRarityFilter.hpp"
#include "items/ItemBlacklist.hpp"
#include "items/ItemKeywordWhitelist.hpp"
#include "input/AimKey.hpp"
#include "app/RefreshRate.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

#if defined(WINSHIPPING_PS4_CONFIG_TEST)
int winshipping_ps4_config_test_syscall3(long, long, long, long);
#endif

namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(Unreal::WeaponCategory::Count)> WeaponNames{"unknown", "pistol", "shotgun", "rifle", "smg", "sniper", "launcher", "bow", "minigun", "melee", "utility", "unarmed"};

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::optional<bool> parseBool(std::string_view value) {
    if (value == "true" || value == "1") return true;
    if (value == "false" || value == "0") return false;
    return std::nullopt;
}

std::optional<std::uint16_t> parseTeleportDelay(std::string_view value) {
    if (value.empty()) return std::nullopt;
    std::uint32_t parsed{};
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed > 10000) return std::nullopt;
    return static_cast<std::uint16_t>(parsed);
}

std::optional<double> parseSmoothing(std::string_view value) {
    try {
        std::size_t used{};
        const double parsed = std::stod(std::string(value), &used);
        if (used == value.size() && Winshipping::Math::isFinite(parsed) && parsed >= 1.0 && parsed <= 1000.0) return parsed;
    } catch (const std::exception&) {
    }
    return std::nullopt;
}

std::optional<double> parseMouseDegreesPerCount(std::string_view value) {
    try {
        std::size_t used{};
        const double parsed = std::stod(std::string(value), &used);
        if (used == value.size() && Winshipping::Math::isFinite(parsed) && parsed >= 0.001 && parsed <= 0.2) return parsed;
    } catch (const std::exception&) {
    }
    return std::nullopt;
}

std::optional<double> parseHeadAimRange(std::string_view value) {
    try {
        std::size_t used{};
        const double parsed = std::stod(std::string(value), &used);
        if (used == value.size() && Winshipping::Math::isFinite(parsed) && parsed >= 0.0 && parsed <= Config::MaximumHeadAimRangeMeters) return parsed;
    } catch (const std::exception&) {
    }
    return std::nullopt;
}

bool parseOptionalSmoothing(std::string_view value, std::optional<double>& output) {
    if (value == "off") {
        output.reset();
        return true;
    }
    const auto parsed = parseSmoothing(value);
    if (!parsed) return false;
    output = parsed;
    return true;
}

std::optional<RgbColor> parseColor(std::string_view value) {
    if (value.size() != 7 || value[0] != '#') return std::nullopt;
    const auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::array<std::uint8_t, 3> channel{};
    for (std::size_t index = 0; index < channel.size(); ++index) {
        const int high = digit(value[1 + index * 2]);
        const int low = digit(value[2 + index * 2]);
        if (high < 0 || low < 0) return std::nullopt;
        channel[index] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return RgbColor{channel[0], channel[1], channel[2]};
}

std::string colorText(RgbColor color) {
    std::ostringstream output;
    output << '#' << std::uppercase << std::hex << std::setfill('0') << std::setw(2) << static_cast<unsigned>(color.red) << std::setw(2) << static_cast<unsigned>(color.green) << std::setw(2) << static_cast<unsigned>(color.blue);
    return output.str();
}

std::string smoothingText(std::optional<double> value) {
    if (!value) return "off";
    std::ostringstream output;
    output << std::fixed << std::setprecision(1) << *value;
    return output.str();
}

bool applyEntry(MenuSettings& settings, std::string_view key, std::string_view value) {
    const auto assignBool = [value](bool& field) {
        const auto parsed = parseBool(value);
        if (!parsed) return false;
        field = *parsed;
        return true;
    };
    if (key == "aim.enabled") return assignBool(settings.aimEnabled);
    if (key == "aim.key") {
        const auto parsed = Winshipping::Input::parseAimKey(value);
        if (!parsed) return false;
        settings.aimKey = *parsed;
        return true;
    }
    if (key == "aim.fov_degrees") {
        const auto parsed = Winshipping::Aim::parseFovDegrees(value);
        if (!parsed) return false;
        settings.aimFovDegrees = *parsed;
        return true;
    }
    if (key == "aim.fov_circle") return assignBool(settings.aimFovCircle);
    if (key == "aim.ignore_downed") return assignBool(settings.ignoreDowned);
    if (key == "aim.mode") {
        if (value == "memory") settings.aimOutputMode = AimOutputMode::Memory;
        else if (value == "mouse") settings.aimOutputMode = AimOutputMode::Mouse;
        else return false;
        return true;
    }
    if (key == "aim.mouse_degrees_per_count") {
        const auto parsed = parseMouseDegreesPerCount(value);
        if (!parsed) return false;
        settings.mouseDegreesPerCount = *parsed;
        return true;
    }
    if (key == "aim.llama") return parseBool(value).has_value();
    if (key == "aim.head_range_meters") {
        const auto parsed = parseHeadAimRange(value);
        if (!parsed) return false;
        settings.headAimRangeMeters = *parsed;
        return true;
    }
    if (key == "aim.llama_smoothing") return parseSmoothing(value).has_value();
    if (key == "aim.ground_item") return parseBool(value).has_value();
    if (key == "aim.smoothing") {
        const auto parsed = parseSmoothing(value);
        if (!parsed) return false;
        settings.smoothing = *parsed;
        return true;
    }
    if (key == "aim.vehicle_smoothing") return parseOptionalSmoothing(value, settings.vehicleSmoothing);
    if (key == "aim.shotgun_head") return assignBool(settings.shotgunHeadAim);
    if (key.substr(0, 11) == "aim.weapon.") {
        for (std::size_t index = 0; index < WeaponNames.size(); ++index) {
            if (key.substr(11) == WeaponNames[index]) return parseOptionalSmoothing(value, settings.weaponSmoothing[index]);
        }
        return false;
    }
    if (key == "visuals.boxes") return assignBool(settings.boxes);
    if (key == "visuals.skeletons") return assignBool(settings.skeletons);
    if (key == "visuals.llamas") return assignBool(settings.llamaMarkers);
    if (key == "visuals.items") return assignBool(settings.itemOverlayEnabled);
    if (key == "visuals.item_include_ammo") return assignBool(settings.itemIncludeAmmo);
    if (key == "visuals.item_hide_owned_or_better") return assignBool(settings.itemHideOwnedOrBetter);
    if (key == "visuals.item_min_rarity") return Winshipping::Items::parseMinimumRarity(value, settings.itemMinimumRarity);
    if (key == "visuals.item_exclude_selected_rarity_weapons") return assignBool(settings.itemExcludeSelectedRarityWeapons);
    if (key == "visuals.item_distance_meters") {
        const auto parsed = parseHeadAimRange(value);
        if (!parsed) return false;
        settings.itemMaxDistanceMeters = *parsed;
        return true;
    }
    if (key == "visuals.item_blacklist_hex") {
        const auto name = Winshipping::Items::decodeBlacklistItem(value);
        if (!name) return false;
        return Winshipping::Items::blacklisted(settings.itemBlacklist, *name) || Winshipping::Items::addBlacklistItem(settings.itemBlacklist, *name);
    }
    if (key == "visuals.item_keyword_hex") {
        const auto keyword = Winshipping::Items::decodeItemKeyword(value);
        if (!keyword) return false;
        return std::find(settings.itemKeywords.begin(), settings.itemKeywords.end(), *keyword) != settings.itemKeywords.end() || Winshipping::Items::addItemKeyword(settings.itemKeywords, *keyword);
    }
    if (key == "visuals.item_keyword_tracers") return assignBool(settings.itemKeywordTracers);
    if (key == "visuals.chests") return assignBool(settings.chestIndicators);
    if (key == "visuals.chest_rare_only") return assignBool(settings.chestRareOnly);
    if (key == "visuals.chest_distance_meters") {
        const auto parsed = parseHeadAimRange(value);
        if (!parsed) return false;
        settings.chestMaxDistanceMeters = *parsed;
        return true;
    }
    if (key == "visuals.vending_machines") return assignBool(settings.vendingMachines);
    if (key == "visuals.vending_min_rarity") return Winshipping::Items::parseMinimumRarity(value, settings.vendingMinimumRarity);
    if (key == "visuals.vending_distance_meters") {
        const auto parsed = parseHeadAimRange(value);
        if (!parsed) return false;
        settings.vendingMaxDistanceMeters = *parsed;
        return true;
    }
    if (key == "visuals.closest_vehicle") return assignBool(settings.closestVehicle);
    if (key.substr(0, 21) == "visuals.vehicle_type.") {
        const auto& definitions = Winshipping::World::vehicleTypeDefinitions();
        for (std::size_t index = 0; index < definitions.size(); ++index) {
            if (key.substr(21) == definitions[index].key) return assignBool(settings.vehicleTypesEnabled[index]);
        }
        return false;
    }
    if (key == "visuals.chams") return parseBool(value).has_value();
    if (key == "visuals.include_bots") return assignBool(settings.ignoreIsABot);
    if (key == "visuals.visible_color" || key == "visuals.occluded_color" || key == "visuals.downed_color") {
        const auto color = parseColor(value);
        if (!color) return false;
        if (key == "visuals.visible_color") settings.visibleColor = *color;
        else if (key == "visuals.occluded_color") settings.occludedColor = *color;
        else settings.downedColor = *color;
        return true;
    }
    if (key == "misc.ignore_teams") return assignBool(settings.ignoreTeams);
    if (key == "misc.overlay_refresh_hz") {
        const auto parsed = Winshipping::App::parseOverlayRefreshRateHz(value);
        if (!parsed) return false;
        settings.overlayRefreshRateHz = *parsed;
        return true;
    }
    if (key == "misc.debug") return assignBool(settings.debug);
    if (key == "misc.debug_possible_chest_sites") return assignBool(settings.debugPossibleChestSites);
    if (key == "misc.nearby_chest_interact_debug") return assignBool(settings.nearbyChestInteractDebug);
    if (key == "misc.vehicle_interact_debug") return assignBool(settings.vehicleInteractDebug);
    if (key == "misc.print_actors") return assignBool(settings.printActors);
    if (key == "misc.cannon_chest_teleport") return assignBool(settings.cannonChestTeleport);
    if (key == "misc.manual_chest_teleport") return assignBool(settings.manualChestTeleport);
    if (key == "misc.cannon_iterative_teleport") return assignBool(settings.cannonIterativeTeleport);
    if (key == "misc.vehicle_fly_debug") return assignBool(settings.vehicleFlyDebug);
    if (key == "misc.boat_chest_projectile") return assignBool(settings.boatChestProjectile);
    if (key == "misc.cannon_no_sweep_test") return assignBool(settings.cannonNoSweepTest);
    if (key == "misc.cannon_ignore_static_obstacles") return assignBool(settings.cannonIgnoreStaticObstacles);
    if (key == "misc.cannon_fly_speed_meters_per_second") {
        const auto parsed = parseHeadAimRange(value);
        if (!parsed || *parsed < 1.0 || *parsed > 150.0) return false;
        settings.cannonFlySpeedMetersPerSecond = *parsed;
        return true;
    }
    if (key == "misc.manual_camera_snap") return parseBool(value).has_value();
    if (key == "misc.teleport_test_mode") return true;
    if (key == "misc.avoid_rare_chests") return assignBool(settings.avoidRareChests);
    if (key == "misc.chest_player_avoidance") return assignBool(settings.chestPlayerAvoidance);
    if (key == "misc.chest_player_avoidance_meters") {
        const auto parsed = parseHeadAimRange(value);
        if (!parsed || *parsed < 1.0 || *parsed > 200.0) return false;
        settings.chestPlayerAvoidanceMeters = *parsed;
        return true;
    }
    if (key == "misc.teleport_delay_floor_ms") {
        const auto parsed = parseTeleportDelay(value);
        if (!parsed) return false;
        settings.teleportDelayFloorMs = *parsed;
        return true;
    }
    if (key == "misc.teleport_delay_ceiling_ms") {
        const auto parsed = parseTeleportDelay(value);
        if (!parsed) return false;
        settings.teleportDelayCeilingMs = *parsed;
        return true;
    }
    if (key == "items.rarity") return true;
    return false;
}

std::string serialize(const MenuSettings& settings) {
    std::ostringstream output;
    output << "# winshipping menu settings\n";
    output << "aim.enabled=" << (settings.aimEnabled ? "true" : "false") << '\n';
    output << "aim.key=" << Winshipping::Input::aimKeySetting(settings.aimKey) << '\n';
    output << "aim.fov_degrees=" << settings.aimFovDegrees << '\n';
    output << "aim.fov_circle=" << (settings.aimFovCircle ? "true" : "false") << '\n';
    output << "aim.ignore_downed=" << (settings.ignoreDowned ? "true" : "false") << '\n';
    output << "aim.mode=" << (settings.aimOutputMode == AimOutputMode::Memory ? "memory" : "mouse") << '\n';
    output << "aim.mouse_degrees_per_count=" << std::fixed << std::setprecision(3) << settings.mouseDegreesPerCount << '\n';
    output << "aim.head_range_meters=" << std::fixed << std::setprecision(1) << settings.headAimRangeMeters << '\n';
    output << "aim.smoothing=" << smoothingText(settings.smoothing) << '\n';
    output << "aim.vehicle_smoothing=" << smoothingText(settings.vehicleSmoothing) << '\n';
    output << "aim.shotgun_head=" << (settings.shotgunHeadAim ? "true" : "false") << '\n';
    for (std::size_t index = 0; index < WeaponNames.size(); ++index) output << "aim.weapon." << WeaponNames[index] << '=' << smoothingText(settings.weaponSmoothing[index]) << '\n';
    output << "visuals.boxes=" << (settings.boxes ? "true" : "false") << '\n';
    output << "visuals.skeletons=" << (settings.skeletons ? "true" : "false") << '\n';
    output << "visuals.llamas=" << (settings.llamaMarkers ? "true" : "false") << '\n';
    output << "visuals.items=" << (settings.itemOverlayEnabled ? "true" : "false") << '\n';
    output << "visuals.item_include_ammo=" << (settings.itemIncludeAmmo ? "true" : "false") << '\n';
    output << "visuals.item_hide_owned_or_better=" << (settings.itemHideOwnedOrBetter ? "true" : "false") << '\n';
    output << "visuals.item_min_rarity=" << Winshipping::Items::minimumRarityName(settings.itemMinimumRarity) << '\n';
    output << "visuals.item_exclude_selected_rarity_weapons=" << (settings.itemExcludeSelectedRarityWeapons ? "true" : "false") << '\n';
    output << "visuals.item_distance_meters=" << std::fixed << std::setprecision(1) << settings.itemMaxDistanceMeters << '\n';
    for (const std::string& name : settings.itemBlacklist) output << "visuals.item_blacklist_hex=" << Winshipping::Items::encodeBlacklistItem(name) << '\n';
    for (const std::string& keyword : settings.itemKeywords) output << "visuals.item_keyword_hex=" << Winshipping::Items::encodeItemKeyword(keyword) << '\n';
    output << "visuals.item_keyword_tracers=" << (settings.itemKeywordTracers ? "true" : "false") << '\n';
    output << "visuals.chests=" << (settings.chestIndicators ? "true" : "false") << '\n';
    output << "visuals.chest_rare_only=" << (settings.chestRareOnly ? "true" : "false") << '\n';
    output << "visuals.chest_distance_meters=" << std::fixed << std::setprecision(1) << settings.chestMaxDistanceMeters << '\n';
    output << "visuals.vending_machines=" << (settings.vendingMachines ? "true" : "false") << '\n';
    output << "visuals.vending_min_rarity=" << Winshipping::Items::minimumRarityName(settings.vendingMinimumRarity) << '\n';
    output << "visuals.vending_distance_meters=" << std::fixed << std::setprecision(1) << settings.vendingMaxDistanceMeters << '\n';
    output << "visuals.closest_vehicle=" << (settings.closestVehicle ? "true" : "false") << '\n';
    const auto& vehicleTypes = Winshipping::World::vehicleTypeDefinitions();
    for (std::size_t index = 0; index < vehicleTypes.size(); ++index) output << "visuals.vehicle_type." << vehicleTypes[index].key << '=' << (settings.vehicleTypesEnabled[index] ? "true" : "false") << '\n';
    output << "visuals.include_bots=" << (settings.ignoreIsABot ? "true" : "false") << '\n';
    output << "visuals.visible_color=" << colorText(settings.visibleColor) << '\n';
    output << "visuals.occluded_color=" << colorText(settings.occludedColor) << '\n';
    output << "visuals.downed_color=" << colorText(settings.downedColor) << '\n';
    output << "misc.ignore_teams=" << (settings.ignoreTeams ? "true" : "false") << '\n';
    output << "misc.overlay_refresh_hz=" << settings.overlayRefreshRateHz << '\n';
    output << "misc.debug=" << (settings.debug ? "true" : "false") << '\n';
    output << "misc.debug_possible_chest_sites=" << (settings.debugPossibleChestSites ? "true" : "false") << '\n';
    output << "misc.print_actors=" << (settings.printActors ? "true" : "false") << '\n';
    output << "misc.cannon_chest_teleport=" << (settings.cannonChestTeleport ? "true" : "false") << '\n';
    output << "misc.nearby_chest_interact_debug=" << (settings.nearbyChestInteractDebug ? "true" : "false") << '\n';
    output << "misc.vehicle_interact_debug=" << (settings.vehicleInteractDebug ? "true" : "false") << '\n';
    output << "misc.manual_chest_teleport=" << (settings.manualChestTeleport ? "true" : "false") << '\n';
    output << "misc.cannon_iterative_teleport=" << (settings.cannonIterativeTeleport ? "true" : "false") << '\n';
    output << "misc.vehicle_fly_debug=" << (settings.vehicleFlyDebug ? "true" : "false") << '\n';
    output << "misc.boat_chest_projectile=" << (settings.boatChestProjectile ? "true" : "false") << '\n';
    output << "misc.cannon_no_sweep_test=" << (settings.cannonNoSweepTest ? "true" : "false") << '\n';
    output << "misc.cannon_ignore_static_obstacles=" << (settings.cannonIgnoreStaticObstacles ? "true" : "false") << '\n';
    output << "misc.cannon_fly_speed_meters_per_second=" << settings.cannonFlySpeedMetersPerSecond << '\n';
    output << "misc.avoid_rare_chests=" << (settings.avoidRareChests ? "true" : "false") << '\n';
    output << "misc.chest_player_avoidance=" << (settings.chestPlayerAvoidance ? "true" : "false") << '\n';
    output << "misc.chest_player_avoidance_meters=" << settings.chestPlayerAvoidanceMeters << '\n';
    output << "misc.teleport_delay_floor_ms=" << settings.teleportDelayFloorMs << '\n';
    output << "misc.teleport_delay_ceiling_ms=" << settings.teleportDelayCeilingMs << '\n';
    return output.str();
}

}

bool loadMenuSettings(const std::filesystem::path& path, MenuSettings& settings, std::vector<std::string>& warnings, std::string& error) {
    error.clear();
    if (path.empty()) return true;
    std::ifstream input(path);
    if (!input) {
        if (errno == ENOENT) return true;
        error = "could not open " + path.string() + ": " + std::strerror(errno);
        return false;
    }
    std::string line;
    unsigned number{};
    std::optional<bool> legacyGroundItem;
    std::optional<bool> legacyPlayerHighlight;
    bool explicitItemOverlay{};
    while (std::getline(input, line)) {
        ++number;
        line = trim(std::move(line));
        if (line.empty() || line[0] == '#') continue;
        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            warnings.push_back(path.string() + ':' + std::to_string(number) + ": invalid setting");
            continue;
        }
        const std::string key = trim(line.substr(0, separator));
        const std::string value = trim(line.substr(separator + 1));
        if (!applyEntry(settings, key, value)) {
            warnings.push_back(path.string() + ':' + std::to_string(number) + ": invalid setting");
            continue;
        }
        if (key == "aim.ground_item") legacyGroundItem = parseBool(value);
        if (key == "visuals.chams") legacyPlayerHighlight = parseBool(value);
        if (key == "visuals.items") explicitItemOverlay = true;
    }
    if (input.bad()) {
        error = "could not read " + path.string();
        return false;
    }
    if (!explicitItemOverlay && legacyGroundItem.value_or(false)) settings.itemOverlayEnabled = true;
    if (legacyPlayerHighlight.value_or(false) && !settings.boxes) {
        settings.boxes = true;
        warnings.push_back("legacy player highlighting was removed; enabled player boxes");
    }
    if (settings.teleportDelayFloorMs > settings.teleportDelayCeilingMs) {
        settings.teleportDelayFloorMs = 0;
        settings.teleportDelayCeilingMs = 0;
        warnings.push_back("teleport delay floor exceeded ceiling; reset delay to 0 ms");
    }
    Winshipping::World::normalizeVehicleCategories(settings.vehicleTypesEnabled);
    return true;
}

#if defined(WINSHIPPING_PS4) && defined(__ORBIS__)
namespace {

int ps4ConfigSyscall3(long number, long first, long second, long third) {
#if defined(WINSHIPPING_PS4_CONFIG_TEST)
    return ::winshipping_ps4_config_test_syscall3(number, first, second, third);
#else
    unsigned char failed;
    asm volatile("syscall; setc %1" : "+a"(number), "=qm"(failed) : "D"(first), "S"(second), "d"(third) : "rcx", "r11", "memory", "cc");
    if (!failed) return static_cast<int>(number);
    errno = static_cast<int>(number);
    return -1;
#endif
}

int ps4ConfigMetadata(const std::filesystem::path& path, struct stat& metadata) {
    errno = 0;
    return ps4ConfigSyscall3(188, reinterpret_cast<long>(path.c_str()), reinterpret_cast<long>(&metadata), 0);
}

bool saveMenuSettingsAtomicPs4(const std::filesystem::path& path, const MenuSettings& settings, std::string& error) {
    error.clear();
    if (path.empty()) {
        error = "config path is unavailable";
        return false;
    }
    const std::filesystem::path directory = path.parent_path();
    struct stat directoryMetadata{};
    const int directoryStatus = ps4ConfigMetadata(directory, directoryMetadata);
    if (directoryStatus != 0 && errno != ENOENT) {
        error = "could not stat config directory: " + std::string(std::strerror(errno));
        return false;
    }
    const bool directoryExisted = directoryStatus == 0;
    if (directoryExisted && !S_ISDIR(directoryMetadata.st_mode)) {
        error = "config parent is not a directory";
        return false;
    }
    struct stat existingMetadata{};
    const int fileStatus = ps4ConfigMetadata(path, existingMetadata);
    if (fileStatus != 0 && errno != ENOENT) {
        error = "could not stat existing config: " + std::string(std::strerror(errno));
        return false;
    }
    const bool fileExisted = fileStatus == 0;
    if (fileExisted && !S_ISREG(existingMetadata.st_mode)) {
        error = "config path is not a regular file";
        return false;
    }
    if (!directoryExisted) {
        std::error_code ec;
        std::filesystem::create_directories(directory, ec);
        if (ec || ps4ConfigMetadata(directory, directoryMetadata) != 0 || !S_ISDIR(directoryMetadata.st_mode)) {
            error = "could not create or verify config directory: " + ec.message();
            return false;
        }
    }
    std::string temporary = path.string() + ".tmp.XXXXXX";
    std::vector<char> name(temporary.begin(), temporary.end());
    name.push_back('\0');
    const int fd = mkstemp(name.data());
    if (fd < 0) {
        error = "could not create temporary config: " + std::string(std::strerror(errno));
        return false;
    }
    struct stat createdMetadata{};
    if (ps4ConfigMetadata(name.data(), createdMetadata) != 0) error = "could not stat temporary config: " + std::string(std::strerror(errno));
    const uid_t owner = createdMetadata.st_uid;
    const gid_t group = createdMetadata.st_gid;
    if (error.empty() && ps4ConfigSyscall3(124, fd, 0600, 0) != 0) error = "PS4 fchmod syscall 124 failed: " + std::string(std::strerror(errno));
    struct stat temporaryMetadata{};
    if (error.empty() && ps4ConfigSyscall3(189, fd, reinterpret_cast<long>(&temporaryMetadata), 0) != 0) error = "PS4 fstat syscall 189 failed: " + std::string(std::strerror(errno));
    if (error.empty()) {
        struct stat pathMetadata{};
        const int pathStatus = ps4ConfigMetadata(name.data(), pathMetadata);
        const bool sameFile = pathStatus == 0 && pathMetadata.st_dev == temporaryMetadata.st_dev && pathMetadata.st_ino == temporaryMetadata.st_ino;
        const bool pathSecure = sameFile && pathMetadata.st_uid == owner && pathMetadata.st_gid == group && (pathMetadata.st_mode & 0777) == 0600;
        if (!pathSecure) {
            error = "temporary config metadata mismatch: expected uid=" + std::to_string(owner) + " gid=" + std::to_string(group) + " mode=384; fstat uid=" + std::to_string(temporaryMetadata.st_uid) + " gid=" + std::to_string(temporaryMetadata.st_gid) + " mode=" + std::to_string(temporaryMetadata.st_mode & 0777);
            if (pathStatus == 0) error += " path uid=" + std::to_string(pathMetadata.st_uid) + " gid=" + std::to_string(pathMetadata.st_gid) + " mode=" + std::to_string(pathMetadata.st_mode & 0777) + " same-file=" + std::to_string(sameFile);
            else error += " path stat failed: " + std::string(std::strerror(errno));
        }
    }
    const std::string contents = error.empty() ? serialize(settings) : std::string{};
    std::size_t written = 0;
    while (error.empty() && written < contents.size()) {
        const ssize_t count = write(fd, contents.data() + written, contents.size() - written);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            error = count == 0 ? "temporary config write made no progress" : "could not write temporary config: " + std::string(std::strerror(errno));
            break;
        }
        written += static_cast<std::size_t>(count);
    }
    if (error.empty() && ps4ConfigSyscall3(95, fd, 0, 0) != 0) error = "PS4 fsync syscall 95 failed: " + std::string(std::strerror(errno));
    if (close(fd) != 0 && error.empty()) error = "could not close temporary config: " + std::string(std::strerror(errno));
    if (error.empty() && ps4ConfigSyscall3(128, reinterpret_cast<long>(name.data()), reinterpret_cast<long>(path.c_str()), 0) != 0) error = "PS4 rename syscall 128 failed: " + std::string(std::strerror(errno));
    if (!error.empty()) {
        (void)ps4ConfigSyscall3(10, reinterpret_cast<long>(name.data()), 0, 0);
        return false;
    }
    return true;
}

}
#endif

bool saveMenuSettingsAtomic(const std::filesystem::path& path, const MenuSettings& settings, std::string& error) {
#if defined(WINSHIPPING_PS4) && defined(__ORBIS__)
    return saveMenuSettingsAtomicPs4(path, settings, error);
#else
    error.clear();
    if (path.empty()) {
        error = "config path is unavailable";
        return false;
    }
    std::error_code ec;
    const bool directoryExisted = std::filesystem::exists(path.parent_path(), ec);
    struct stat configOwner{};
    bool haveConfigOwner = false;
    if (geteuid() == 0) {
        auto ancestor = path.parent_path();
        while (!ancestor.empty()) {
            if (stat(ancestor.c_str(), &configOwner) == 0) { haveConfigOwner = true; break; }
            const auto parent = ancestor.parent_path();
            if (parent == ancestor) break;
            ancestor = parent;
        }
    }
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        error = "could not create " + path.parent_path().string() + ": " + ec.message();
        return false;
    }
    if (!directoryExisted && haveConfigOwner && chown(path.parent_path().c_str(), configOwner.st_uid, configOwner.st_gid) != 0) {
        error = "could not set config directory owner: " + std::string(std::strerror(errno));
        return false;
    }
    std::string temporary = path.string() + ".tmp.XXXXXX";
    std::vector<char> name(temporary.begin(), temporary.end());
    name.push_back('\0');
    const int fd = mkstemp(name.data());
    if (fd < 0) {
        error = "could not create temporary config: " + std::string(std::strerror(errno));
        return false;
    }
    if (fchmod(fd, 0600) != 0 || (haveConfigOwner && fchown(fd, configOwner.st_uid, configOwner.st_gid) != 0)) {
        error = "could not set config file ownership: " + std::string(std::strerror(errno));
        close(fd);
        unlink(name.data());
        return false;
    }
    const std::string contents = serialize(settings);
    std::size_t written{};
    while (written < contents.size()) {
        const ssize_t count = write(fd, contents.data() + written, contents.size() - written);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        written += static_cast<std::size_t>(count);
    }
    const bool completed = written == contents.size();
    const int closeResult = close(fd);
    if (!completed || closeResult != 0 || rename(name.data(), path.c_str()) != 0) {
        error = "could not save " + path.string() + ": " + std::strerror(errno);
        unlink(name.data());
        return false;
    }
    return true;
#endif
}
