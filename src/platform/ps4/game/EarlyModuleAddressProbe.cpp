#include "platform/ps4/game/EarlyModuleAddressProbe.hpp"

#include <type_traits>

namespace Winshipping::Ps4::Game {

static_assert(std::is_standard_layout_v<EarlyModuleAddressEntry>);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(sizeof(EarlyModuleAddressEntry) == 856u);
static_assert(sizeof(EarlyModuleAddressProbe) == 2576u);
static_assert(offsetof(EarlyModuleAddressProbe, entries) == 8u);
static_assert(offsetof(EarlyModuleAddressEntry, extended) == 72u);
static_assert(offsetof(EarlyModuleAddressEntry, standard) == 504u);

bool captureEarlyModuleAddressProbe(EarlyModuleAddressProbe& output, EarlyModuleAddressProbeOps ops) {
    if (!ops.prepare || !ops.extended || !ops.standard) return false;
    std::uint32_t idle{};
    if (!output.phase.compare_exchange_strong(idle, 1u, std::memory_order_acq_rel, std::memory_order_acquire)) return false;
    const std::array<EarlyModuleAddressKind, 3> kinds{EarlyModuleAddressKind::VideoOutRegister, EarlyModuleAddressKind::GnmSubmitAndFlip, EarlyModuleAddressKind::CallbackVideoOutRegister};
    bool complete = true;
    for (std::size_t index = 0; index < kinds.size(); ++index) {
        EarlyModuleAddressEntry& entry = output.entries[index];
        entry.kind = kinds[index];
        entry.preflightResult = ops.prepare(ops.context, entry.kind, entry);
        if (entry.preflightResult != 0) { complete = false; continue; }
        entry.extended.size = sizeof(entry.extended);
        entry.extendedResult = ops.extended(ops.context, entry.target, 1u, entry.extended);
        if (entry.extendedResult != 0) { complete = false; continue; }
        if (entry.extended.id < 0) { complete = false; continue; }
        entry.standard.handle = static_cast<std::uint32_t>(entry.extended.id);
        entry.standardResult = ops.standard(ops.context, entry.extended.id, entry.standard);
        if (entry.standardResult != 0) complete = false;
    }
    output.phase.store(2u, std::memory_order_release);
    return complete;
}

}
