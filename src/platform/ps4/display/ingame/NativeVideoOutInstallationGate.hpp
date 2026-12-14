#pragma once

#include <cstdint>
#include <memory>

namespace Winshipping::Ps4::Ingame {

struct NativeVideoOutInstallationGate {
    std::shared_ptr<void> context{};
    // Verifies all Register, Unregister, Close, and GNM import slots against
    // the callbacks that feed the matching registration tracker.
    bool (*allSlotsInstalled)(void*) noexcept{};
    bool (*ready)(void*) noexcept{};
    // Monotonic, even when stable and odd during coordinator mutation. This
    // does not observe unrelated writes to the process import slots.
    std::uint64_t (*sequence)(void*) noexcept{};
};

}
