#include "platform/ps4/game/DebugLog.hpp"

#include <orbis/libkernel.h>

#include <atomic>
#include <cstdint>
#include <mutex>

extern "C" int winshipping_runtime_configure_loopback(std::uint32_t width, std::uint32_t height);
extern "C" int winshipping_runtime_start_shell();

extern "C" __attribute__((visibility("default"))) std::atomic<std::int32_t> winshipping_ps4_shell_producer_status{0};

namespace {

constexpr std::uint32_t ViewportWidth = 1920;
constexpr std::uint32_t ViewportHeight = 1080;
std::mutex workerMutex;
std::atomic<bool> stopRequested{false};
OrbisPthread worker{};
bool workerJoinable{};
bool unloading{};

void* startupThreadMain(void*) {
    try {
        winshipping_ps4_shell_producer_status.store(1, std::memory_order_release);
        if (stopRequested.load(std::memory_order_acquire)) return nullptr;
        const int configured = winshipping_runtime_configure_loopback(ViewportWidth, ViewportHeight);
        if (configured != 0) {
            winshipping_ps4_shell_producer_status.store(configured, std::memory_order_release);
            Winshipping::Ps4::Game::debugLogf("winshipping PS4 ShellUI producer: loopback configuration failed result=%d\n", configured);
            return nullptr;
        }
        if (stopRequested.load(std::memory_order_acquire)) return nullptr;
        const int started = winshipping_runtime_start_shell();
        if (started != 0) {
            winshipping_ps4_shell_producer_status.store(started, std::memory_order_release);
            Winshipping::Ps4::Game::debugLogf("winshipping PS4 ShellUI producer: runtime start failed result=%d\n", started);
            return nullptr;
        }
        winshipping_ps4_shell_producer_status.store(2, std::memory_order_release);
        sceKernelDebugOutText(0, "winshipping PS4 ShellUI producer: runtime started\n");
        while (!stopRequested.load(std::memory_order_acquire)) sceKernelUsleep(1000000u);
    } catch (...) {
        winshipping_ps4_shell_producer_status.store(-24, std::memory_order_release);
        sceKernelDebugOutText(0, "winshipping PS4 ShellUI producer: startup worker exception\n");
    }
    return nullptr;
}

}

extern "C" __attribute__((visibility("default"))) int plugin_load(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    std::lock_guard<std::mutex> lock(workerMutex);
    if (unloading || workerJoinable) return 0;
    stopRequested.store(false, std::memory_order_release);
    winshipping_ps4_shell_producer_status.store(0, std::memory_order_release);
    if (scePthreadCreate(&worker, nullptr, startupThreadMain, nullptr, "winshipping-shell-tx") == 0) workerJoinable = true;
    else {
        winshipping_ps4_shell_producer_status.store(-19, std::memory_order_release);
        sceKernelDebugOutText(0, "winshipping PS4 ShellUI producer: startup worker creation failed\n");
    }
    return 0;
}

extern "C" int winshipping_production_stop_for_unload() {
    std::lock_guard<std::mutex> lock(workerMutex);
    unloading = true;
    stopRequested.store(true, std::memory_order_release);
    if (!workerJoinable) return 0;
    if (scePthreadJoin(worker, nullptr) != 0) return -6;
    workerJoinable = false;
    return 0;
}
