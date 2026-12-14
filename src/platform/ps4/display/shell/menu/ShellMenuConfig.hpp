#pragma once

#include "app/MenuSettings.hpp"

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace Winshipping::Ps4::Shell {

class ShellMenuConfig {
public:
    explicit ShellMenuConfig(std::filesystem::path path);

    bool load(MenuSettings& settings, std::vector<std::string>& warnings, std::string& error) const;
    void markChanged(std::chrono::steady_clock::time_point now);
    bool saveIfDue(const MenuSettings& settings, std::chrono::steady_clock::time_point now, std::string& error);
    bool flush(const MenuSettings& settings, std::string& error);
    bool dirty() const { return dirty_; }
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    std::chrono::steady_clock::time_point nextSave_{};
    bool dirty_{};
};

}
