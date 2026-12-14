#pragma once

#include <atomic>
#include <cstdint>
#include <limits>

namespace Winshipping::Ps4::Ingame {

enum class NativeFirstDisplayEventKind : std::uint8_t { VideoOutRegister, GnmSubmit };
inline constexpr std::int32_t NativeFirstDisplayResultUnknown = std::numeric_limits<std::int32_t>::min();

struct NativeFirstDisplayEvent {
    NativeFirstDisplayEventKind kind{};
    std::uint64_t order{};
    std::int32_t handle{};
    std::int32_t index{};
    std::int32_t count{};
    std::int32_t result{};
    bool surfaceTracked{};
    bool callbackArmed{};
};

// The hot callbacks only claim and publish a fixed-size record. Logging is
// deliberately deferred to a caller outside VideoOut and GNM callbacks.
class NativeFirstDisplayEventSlot {
public:
    std::uint64_t begin() noexcept {
        if (phase_.load(std::memory_order_relaxed) != 0u) return 0u;
        std::uint8_t idle = 0u;
        if (!phase_.compare_exchange_strong(idle, 1u, std::memory_order_acq_rel, std::memory_order_acquire)) return 0u;
        return nextOrder_.fetch_add(1u, std::memory_order_relaxed);
    }

    void publish(NativeFirstDisplayEvent event) noexcept {
        event_ = event;
        phase_.store(2u, std::memory_order_release);
    }

    bool snapshot(NativeFirstDisplayEvent& output) const noexcept {
        if (phase_.load(std::memory_order_acquire) != 2u) return false;
        output = event_;
        return true;
    }

    bool takeForLog(NativeFirstDisplayEvent& output) noexcept {
        if (!snapshot(output)) return false;
        bool pending = false;
        return logged_.compare_exchange_strong(pending, true, std::memory_order_acq_rel, std::memory_order_acquire);
    }

private:
    inline static std::atomic<std::uint64_t> nextOrder_{1u};
    std::atomic<std::uint8_t> phase_{0u};
    std::atomic<bool> logged_{false};
    NativeFirstDisplayEvent event_{};
};

static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(std::atomic<std::uint8_t>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);

inline NativeFirstDisplayEventSlot firstVideoOutRegisterEvent;
inline NativeFirstDisplayEventSlot firstGnmSubmitEvent;

template <typename Log> void drainNativeFirstDisplayEvents(Log&& log) {
    NativeFirstDisplayEvent registration{};
    NativeFirstDisplayEvent submit{};
    const bool haveRegistration = firstVideoOutRegisterEvent.takeForLog(registration);
    const bool haveSubmit = firstGnmSubmitEvent.takeForLog(submit);
    if (haveRegistration && haveSubmit && submit.order < registration.order) {
        log(submit);
        log(registration);
        return;
    }
    if (haveRegistration) log(registration);
    if (haveSubmit) log(submit);
}

}
