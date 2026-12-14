#include "platform/ps4/game/EarlyModuleInventory.hpp"

#include <algorithm>
#include <limits>
#include <type_traits>

namespace Winshipping::Ps4::Game {

static_assert(sizeof(EarlyModuleSegment) == 16u);
static_assert(sizeof(EarlyModuleEntry) == 352u);
static_assert(sizeof(EarlyModuleInventory) == 16u + EarlyModuleInventoryCapacity * sizeof(EarlyModuleEntry));
static_assert(std::is_standard_layout_v<EarlyModuleEntry>);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

bool captureEarlyModuleInventory(EarlyModuleInventory& output, EarlyModuleInventoryOps ops) noexcept {
    if (!ops.list || !ops.info) return false;
    std::uint32_t idle{};
    if (!output.phase.compare_exchange_strong(idle, 1u, std::memory_order_acq_rel, std::memory_order_acquire)) return false;
    std::array<std::uint32_t, EarlyModuleInventoryCapacity> handles{};
    std::size_t reported{};
    output.listResult = ops.list(ops.context, handles.data(), handles.size(), reported);
    output.reportedCount = static_cast<std::uint32_t>(std::min(reported, static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())));
    if (output.listResult == 0) {
        output.capturedCount = static_cast<std::uint32_t>(std::min(reported, handles.size()));
        for (std::uint32_t index = 0; index < output.capturedCount; ++index) {
            auto& entry = output.entries[index];
            entry.handle = handles[index];
            entry.infoResult = ops.info(ops.context, entry.handle, entry);
        }
    }
    output.phase.store(2u, std::memory_order_release);
    return output.listResult == 0;
}

}
