#pragma once

#include "platform/ps4/game/RuntimeDisplayGate.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <utility>

namespace Winshipping::Ps4::Game {

// A future native activation owner must derive these fields from its installed
// callback, current VideoOut registration, owned GPU leases, and completion
// source. Sequence is nonzero and even while stable, odd during any mutation.
// Both methods must use bounded, nonblocking reads and must not call back into
// NativeRuntime: startup samples them while holding its lifecycle lock.
// status() must read mutable fields atomically; sequence checks do not make
// unsynchronized non-atomic reads safe in C++.
class NativeIngameConsumerSource {
public:
    virtual ~NativeIngameConsumerSource() = default;
    virtual std::uint64_t sequence() const noexcept = 0;
    virtual NativeIngameConsumerStatus status() const noexcept = 0;
};

struct NativeIngameConsumerSample {
    NativeIngameConsumerStatus status{};
    std::uint64_t sequence{};

    bool coherent() const { return sequence && !(sequence & 1u); }
    bool ready() const { return coherent() && status.submitCallbackInstalled && status.surfaceRegistered && status.gpuResourcesReady && status.coherentCompletionAvailable; }
    bool initialReady() const { return coherent() && status.submitCallbackInstalled && status.surfaceRegistered && status.gpuResourcesReady && status.initialSubmissionReady; }
};

// Retains one evidence source for the title process lifetime. Configuration
// alone cannot produce a ready sample, and an unstable source fails closed.
class NativeIngameConsumerEvidence {
public:
    bool bind(std::shared_ptr<const NativeIngameConsumerSource> source) {
        if (!source) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if (source_) return false;
        source_ = std::move(source);
        return true;
    }

    NativeIngameConsumerSample snapshot() const {
        std::shared_ptr<const NativeIngameConsumerSource> source;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            source = source_;
        }
        if (!source) return {};
        const std::uint64_t before = source->sequence();
        if (!before || (before & 1u)) return {};
        const NativeIngameConsumerStatus status = source->status();
        const std::uint64_t after = source->sequence();
        if (before != after || (after & 1u)) return {};
        return {status, after};
    }

    bool stillCurrent(const NativeIngameConsumerSample& prior) const {
        if (!prior.ready()) return false;
        const NativeIngameConsumerSample current = snapshot();
        return current.ready() && current.sequence == prior.sequence;
    }

    bool stillInitialCurrent(const NativeIngameConsumerSample& prior) const {
        if (!prior.initialReady()) return false;
        const NativeIngameConsumerSample current = snapshot();
        return current.initialReady() && current.sequence == prior.sequence;
    }

private:
    mutable std::mutex mutex_;
    std::shared_ptr<const NativeIngameConsumerSource> source_;
};

}
