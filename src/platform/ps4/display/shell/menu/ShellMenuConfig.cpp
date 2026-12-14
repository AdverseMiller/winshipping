#include "ShellMenuConfig.hpp"

#include <algorithm>
#include <utility>

namespace Winshipping::Ps4::Shell {
namespace {

constexpr auto SaveDebounce = std::chrono::milliseconds(500);
constexpr auto SaveRetry = std::chrono::seconds(2);
constexpr std::uint16_t MaximumPs4RefreshHz = 60;

}

ShellMenuConfig::ShellMenuConfig(std::filesystem::path path) : path_(std::move(path)) {}

bool ShellMenuConfig::load(MenuSettings& settings, std::vector<std::string>& warnings, std::string& error) const {
    MenuSettings loaded = settings;
    warnings.clear();
    if (!loadMenuSettings(path_, loaded, warnings, error)) return false;
    loaded.overlayRefreshRateHz = std::clamp<std::uint16_t>(loaded.overlayRefreshRateHz, 1u, MaximumPs4RefreshHz);
    settings = std::move(loaded);
    return true;
}

void ShellMenuConfig::markChanged(std::chrono::steady_clock::time_point now) {
    dirty_ = true;
    nextSave_ = now + SaveDebounce;
}

bool ShellMenuConfig::saveIfDue(const MenuSettings& settings, std::chrono::steady_clock::time_point now, std::string& error) {
    error.clear();
    if (!dirty_ || now < nextSave_) return true;
    if (saveMenuSettingsAtomic(path_, settings, error)) {
        dirty_ = false;
        return true;
    }
    nextSave_ = now + SaveRetry;
    return false;
}

bool ShellMenuConfig::flush(const MenuSettings& settings, std::string& error) {
    error.clear();
    if (!dirty_) return true;
    if (!saveMenuSettingsAtomic(path_, settings, error)) return false;
    dirty_ = false;
    return true;
}

}
