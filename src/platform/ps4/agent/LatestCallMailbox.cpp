#include "platform/ps4/agent/LatestCallMailbox.hpp"

#include <limits>

namespace Winshipping::Ps4::Agent {
namespace {

constexpr std::uint64_t PublishLifetimeMicroseconds = 150000;
constexpr std::uint64_t MinimumExecutionIntervalMicroseconds = 16000;

}

void LatestCallMailbox::publish(const ReflectedCall& call, std::uint64_t nowMicroseconds) {
    ReflectedBatch batch{};
    batch.count = 1;
    batch.calls[0] = call;
    publish(batch, nowMicroseconds);
}

void LatestCallMailbox::publish(const ReflectedBatch& batch, std::uint64_t nowMicroseconds) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const bool differentTarget = batch_.calls[0].target != batch.calls[0].target || batch_.calls[0].world != batch.calls[0].world || batch_.calls[0].functionIndex != batch.calls[0].functionIndex || batch_.count != batch.count;
    batch_ = batch;
    once_ = false;
    ++generation_;
    if (differentTarget) lastExecution_ = 0;
    expiresAt_ = nowMicroseconds > std::numeric_limits<std::uint64_t>::max() - PublishLifetimeMicroseconds ? std::numeric_limits<std::uint64_t>::max() : nowMicroseconds + PublishLifetimeMicroseconds;
    active_.store(true, std::memory_order_release);
}

void LatestCallMailbox::publishOnce(const ReflectedBatch& batch, std::uint64_t nowMicroseconds) {
    const std::lock_guard<std::mutex> lock(mutex_);
    batch_ = batch;
    once_ = true;
    ++generation_;
    lastExecution_ = 0;
    expiresAt_ = nowMicroseconds > std::numeric_limits<std::uint64_t>::max() - PublishLifetimeMicroseconds ? std::numeric_limits<std::uint64_t>::max() : nowMicroseconds + PublishLifetimeMicroseconds;
    active_.store(true, std::memory_order_release);
}

std::optional<DueLatestCall> LatestCallMailbox::takeDue(std::uint64_t nowMicroseconds) {
    if (!active_.load(std::memory_order_acquire) || !mutex_.try_lock()) return std::nullopt;
    std::optional<DueLatestCall> result;
    if (nowMicroseconds > expiresAt_) active_.store(false, std::memory_order_release);
    else if (!lastExecution_ || nowMicroseconds - lastExecution_ >= MinimumExecutionIntervalMicroseconds) {
        lastExecution_ = nowMicroseconds;
        result = DueLatestCall{batch_, generation_};
        if (once_) active_.store(false, std::memory_order_release);
    }
    mutex_.unlock();
    return result;
}

void LatestCallMailbox::clear() {
    const std::lock_guard<std::mutex> lock(mutex_);
    active_.store(false, std::memory_order_release);
    ++generation_;
    lastExecution_ = 0;
}

void LatestCallMailbox::clearIfGeneration(std::uint64_t generation) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (generation == generation_) { active_.store(false, std::memory_order_release); lastExecution_ = 0; }
}

bool LatestCallMailbox::active() const { return active_.load(std::memory_order_acquire); }

}
