#pragma once

#include "Unreal.hpp"
#include "Config.hpp"
#include "overlay/Color.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

enum class AimOutputMode { Memory, Mouse };

struct MenuSettings {
    double smoothing{Config::DefaultSmoothing};
    double mouseDegreesPerCount{0.05};
    AimOutputMode aimOutputMode{AimOutputMode::Memory};
    std::optional<double> vehicleSmoothing;
    std::array<std::optional<double>, static_cast<std::size_t>(Unreal::WeaponCategory::Count)> weaponSmoothing{};
    bool aimEnabled{true};
    bool llamaAimEnabled{true};
    bool groundItemAimEnabled{true};
    bool ignoreIsABot{true};
    bool ignoreTeams{};
    bool boxes{true};
    bool chams{};
    bool debug{};
    bool printActors{};
    bool menuEnabled{true};
    RgbColor visibleColor{0, 255, 0};
    RgbColor occludedColor{255, 0, 0};
    std::optional<Unreal::ItemRarity> rarity;
    std::string itemName;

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
