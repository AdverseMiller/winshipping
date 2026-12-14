#include "platform/ps4/display/shell/runtime/WallClock.hpp"
#include "platform/ps4/display/shell/runtime/WallClockC.h"

#include <limits>

#if defined(__ORBIS__)
#include <orbis/libkernel.h>
#endif

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::WallClockStats g_shellWallClockStats{};

namespace Winshipping::Ps4::Shell {

bool wallMicrosecondsFromTicks(std::uint64_t ticks, std::uint64_t frequency, std::uint64_t& microseconds) {
    if (frequency < 1000000 || frequency > 100000000000ULL) return false;
    const std::uint64_t seconds = ticks / frequency;
    if (seconds > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() / 1000000000LL)) return false;
    microseconds = seconds * 1000000 + (ticks % frequency) * 1000000 / frequency;
    return true;
}

}

extern "C" __attribute__((visibility("default"))) std::uint64_t shell_wall_microseconds(void) {
#if defined(__ORBIS__)
    const std::uint64_t frequency = sceKernelGetTscFrequency();
    const std::uint64_t ticks = sceKernelReadTsc();
    std::uint64_t microseconds{};
    if (Winshipping::Ps4::Shell::wallMicrosecondsFromTicks(ticks, frequency, microseconds)) {
        __atomic_store_n(&g_shellWallClockStats.ticks, ticks, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellWallClockStats.frequency, frequency, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellWallClockStats.microseconds, microseconds, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellWallClockStats.usingTsc, 1u, __ATOMIC_RELEASE);
        return microseconds;
    }
#endif
    __atomic_store_n(&g_shellWallClockStats.usingTsc, 0u, __ATOMIC_RELEASE);
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

namespace Winshipping::Ps4::Shell {

std::chrono::steady_clock::time_point wallClockNow() { return std::chrono::steady_clock::time_point{std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::microseconds{static_cast<std::int64_t>(shell_wall_microseconds())})}; }

}
