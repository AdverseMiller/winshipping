#pragma once

#include "platform/ps4/agent/CommandWire.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>

namespace Winshipping::Ps4::Agent {

struct DueLatestCall {
    ReflectedBatch batch{};
    std::uint64_t generation{};
};

class LatestCallMailbox {
  public:
    void publish(const ReflectedCall& call, std::uint64_t nowMicroseconds);
    void publish(const ReflectedBatch& batch, std::uint64_t nowMicroseconds);
    void publishOnce(const ReflectedBatch& batch, std::uint64_t nowMicroseconds);
    std::optional<DueLatestCall> takeDue(std::uint64_t nowMicroseconds);
    void clear();
    void clearIfGeneration(std::uint64_t generation);
    bool active() const;

  private:
    mutable std::mutex mutex_;
    std::atomic<bool> active_{};
    ReflectedBatch batch_{};
    std::uint64_t generation_{};
    std::uint64_t expiresAt_{};
    std::uint64_t lastExecution_{};
    bool once_{};
};

}
