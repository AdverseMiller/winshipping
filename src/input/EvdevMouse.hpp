#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

std::vector<std::string> evdevInputPaths(std::string_view xml);

class EvdevMouse {
  public:
    EvdevMouse() = default;
    ~EvdevMouse();
    EvdevMouse(const EvdevMouse&) = delete;
    EvdevMouse& operator=(const EvdevMouse&) = delete;

    bool openForDomain(const std::string& domain, const std::optional<std::string>& preferredPath, std::string& error);
    bool sendRelative(int x, int y, std::string& error);
    const std::string& path() const { return path_; }

  private:
    int fd_{-1};
    std::string path_;
};
