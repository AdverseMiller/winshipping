#pragma once

#include <atomic>

namespace Winshipping::Ps4::Ingame {

// An installer and an unload request race through this one process-wide CAS.
// Once pinned, a callback may already be executing and this PRX must remain
// mapped until process exit. Once unload is approved, no install may begin.
enum class ProcessLifetimeImportState : unsigned char { Open, Pinned, UnloadApproved };
inline std::atomic<ProcessLifetimeImportState> processLifetimeImportState{ProcessLifetimeImportState::Open};
static_assert(std::atomic<ProcessLifetimeImportState>::is_always_lock_free);

inline bool pinProcessLifetimeImportCallbacks() noexcept {
    ProcessLifetimeImportState expected = ProcessLifetimeImportState::Open;
    return processLifetimeImportState.compare_exchange_strong(expected, ProcessLifetimeImportState::Pinned, std::memory_order_acq_rel, std::memory_order_acquire) || expected == ProcessLifetimeImportState::Pinned;
}

inline bool approveProcessLifetimeImportUnload() noexcept {
    ProcessLifetimeImportState expected = ProcessLifetimeImportState::Open;
    return processLifetimeImportState.compare_exchange_strong(expected, ProcessLifetimeImportState::UnloadApproved, std::memory_order_acq_rel, std::memory_order_acquire) || expected == ProcessLifetimeImportState::UnloadApproved;
}

inline bool processLifetimeImportCallbacksPinned() noexcept { return processLifetimeImportState.load(std::memory_order_acquire) == ProcessLifetimeImportState::Pinned; }

}
