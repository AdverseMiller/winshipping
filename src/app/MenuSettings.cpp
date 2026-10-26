#include "app/MenuSettings.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(Unreal::WeaponCategory::Count)> WeaponNames{"unknown", "pistol", "shotgun", "rifle", "smg", "sniper", "launcher", "bow", "minigun", "melee", "utility", "unarmed"};
constexpr std::array<std::string_view, 8> RarityNames{"common", "uncommon", "rare", "epic", "legendary", "mythic", "transcendent", "unattainable"};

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

std::optional<double> parseSmoothing(std::string_view value) {
    try {
        std::size_t used{};
        const double parsed = std::stod(std::string(value), &used);
        if (used == value.size() && std::isfinite(parsed) && parsed >= 1.0 && parsed <= 1000.0) return parsed;
    } catch (const std::exception&) {
    }
    return std::nullopt;
}

std::optional<double> parseMouseDegreesPerCount(std::string_view value) {
    try {
        std::size_t used{};
        const double parsed = std::stod(std::string(value), &used);
        if (used == value.size() && std::isfinite(parsed) && parsed >= 0.001 && parsed <= 0.2) return parsed;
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
    if (key == "aim.llama") return assignBool(settings.llamaAimEnabled);
    if (key == "aim.ground_item") return assignBool(settings.groundItemAimEnabled);
    if (key == "aim.smoothing") {
        const auto parsed = parseSmoothing(value);
        if (!parsed) return false;
        settings.smoothing = *parsed;
        return true;
    }
    if (key == "aim.vehicle_smoothing") return parseOptionalSmoothing(value, settings.vehicleSmoothing);
    if (key.substr(0, 11) == "aim.weapon.") {
        for (std::size_t index = 0; index < WeaponNames.size(); ++index) {
            if (key.substr(11) == WeaponNames[index]) return parseOptionalSmoothing(value, settings.weaponSmoothing[index]);
        }
        return false;
    }
    if (key == "visuals.boxes") return assignBool(settings.boxes);
    if (key == "visuals.chams") return assignBool(settings.chams);
    if (key == "visuals.include_bots") return assignBool(settings.ignoreIsABot);
    if (key == "visuals.visible_color" || key == "visuals.occluded_color") {
        const auto color = parseColor(value);
        if (!color) return false;
        if (key == "visuals.visible_color") settings.visibleColor = *color;
        else settings.occludedColor = *color;
        return true;
    }
    if (key == "misc.ignore_teams") return assignBool(settings.ignoreTeams);
    if (key == "misc.debug") return assignBool(settings.debug);
    if (key == "misc.print_actors") return assignBool(settings.printActors);
    if (key == "items.rarity") {
        if (value == "off") {
            settings.rarity.reset();
            return true;
        }
        for (std::size_t index = 0; index < RarityNames.size(); ++index) {
            if (value == RarityNames[index]) {
                settings.rarity = static_cast<Unreal::ItemRarity>(index);
                return true;
            }
        }
    }
    return false;
}

std::string serialize(const MenuSettings& settings) {
    std::ostringstream output;
    output << "# winshipping menu settings\n";
    output << "aim.enabled=" << (settings.aimEnabled ? "true" : "false") << '\n';
    output << "aim.mode=" << (settings.aimOutputMode == AimOutputMode::Memory ? "memory" : "mouse") << '\n';
    output << "aim.mouse_degrees_per_count=" << std::fixed << std::setprecision(3) << settings.mouseDegreesPerCount << '\n';
    output << "aim.llama=" << (settings.llamaAimEnabled ? "true" : "false") << '\n';
    output << "aim.ground_item=" << (settings.groundItemAimEnabled ? "true" : "false") << '\n';
    output << "aim.smoothing=" << smoothingText(settings.smoothing) << '\n';
    output << "aim.vehicle_smoothing=" << smoothingText(settings.vehicleSmoothing) << '\n';
    for (std::size_t index = 0; index < WeaponNames.size(); ++index) output << "aim.weapon." << WeaponNames[index] << '=' << smoothingText(settings.weaponSmoothing[index]) << '\n';
    output << "visuals.boxes=" << (settings.boxes ? "true" : "false") << '\n';
    output << "visuals.chams=" << (settings.chams ? "true" : "false") << '\n';
    output << "visuals.include_bots=" << (settings.ignoreIsABot ? "true" : "false") << '\n';
    output << "visuals.visible_color=" << colorText(settings.visibleColor) << '\n';
    output << "visuals.occluded_color=" << colorText(settings.occludedColor) << '\n';
    output << "misc.ignore_teams=" << (settings.ignoreTeams ? "true" : "false") << '\n';
    output << "misc.debug=" << (settings.debug ? "true" : "false") << '\n';
    output << "misc.print_actors=" << (settings.printActors ? "true" : "false") << '\n';
    output << "items.rarity=" << (settings.rarity ? std::string(RarityNames[static_cast<std::size_t>(*settings.rarity)]) : "off") << '\n';
    return output.str();
}

}

MenuSettings::MenuSettings() {
    weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Sniper)] = 1.0;
    weaponSmoothing[static_cast<std::size_t>(Unreal::WeaponCategory::Shotgun)] = 9.0;
}

std::filesystem::path defaultMenuSettingsPath() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return std::filesystem::path(xdg) / "winshipping" / "config.ini";
    const char* home = std::getenv("HOME");
    if (home && *home) return std::filesystem::path(home) / ".config" / "winshipping" / "config.ini";
    return {};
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
    while (std::getline(input, line)) {
        ++number;
        line = trim(std::move(line));
        if (line.empty() || line[0] == '#') continue;
        const auto separator = line.find('=');
        if (separator == std::string::npos || !applyEntry(settings, trim(line.substr(0, separator)), trim(line.substr(separator + 1)))) warnings.push_back(path.string() + ':' + std::to_string(number) + ": invalid setting");
    }
    if (input.bad()) {
        error = "could not read " + path.string();
        return false;
    }
    if (settings.boxes && settings.chams) {
        settings.chams = false;
        warnings.push_back("boxes and chams were both enabled; keeping boxes");
    }
    return true;
}

bool saveMenuSettingsAtomic(const std::filesystem::path& path, const MenuSettings& settings, std::string& error) {
    error.clear();
    if (path.empty()) {
        error = "HOME and XDG_CONFIG_HOME are unavailable";
        return false;
    }
    std::error_code ec;
    const bool directoryExisted = std::filesystem::exists(path.parent_path(), ec);
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        error = "could not create " + path.parent_path().string() + ": " + ec.message();
        return false;
    }
    struct stat homeStat{};
    const char* home = std::getenv("HOME");
    const bool useHomeOwner = geteuid() == 0 && home && stat(home, &homeStat) == 0;
    if (!directoryExisted && useHomeOwner && chown(path.parent_path().c_str(), homeStat.st_uid, homeStat.st_gid) != 0) {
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
    if (fchmod(fd, 0600) != 0 || (useHomeOwner && fchown(fd, homeStat.st_uid, homeStat.st_gid) != 0)) {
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
}
