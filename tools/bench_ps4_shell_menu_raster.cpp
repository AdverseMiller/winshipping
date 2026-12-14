#include "platform/ps4/display/shell/menu/ShellMenu.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

int main() {
    constexpr std::uint32_t width = 1920u;
    constexpr std::uint32_t height = 1080u;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4u);
    if (shell_menu_create() != 0) return 1;
    for (int iteration = 0; iteration < 10; ++iteration) if (shell_menu_render_rgba(pixels.data(), pixels.size(), width, height) != 0) return 2;
    std::vector<double> milliseconds;
    milliseconds.reserve(100);
    for (int iteration = 0; iteration < 100; ++iteration) {
        const auto before = std::chrono::steady_clock::now();
        if (shell_menu_render_rgba(pixels.data(), pixels.size(), width, height) != 0) return 3;
        const auto after = std::chrono::steady_clock::now();
        milliseconds.push_back(std::chrono::duration<double, std::milli>(after - before).count());
    }
    std::sort(milliseconds.begin(), milliseconds.end());
    std::uint64_t hash = UINT64_C(14695981039346656037);
    for (const std::uint8_t byte : pixels) hash = (hash ^ byte) * UINT64_C(1099511628211);
    std::printf("frames=100 min_ms=%.3f median_ms=%.3f p95_ms=%.3f hash=%016llx\n", milliseconds.front(), milliseconds[50], milliseconds[95], static_cast<unsigned long long>(hash));
    shell_menu_destroy();
    return 0;
}
