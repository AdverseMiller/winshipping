#include "platform/ps4/game/NativeIngameConsumerEvidence.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <memory>
#include <thread>

namespace {

class MutableSource final : public Winshipping::Ps4::Game::NativeIngameConsumerSource {
public:
    std::uint64_t sequence() const noexcept override { return sequence_.load(std::memory_order_acquire); }

    Winshipping::Ps4::Game::NativeIngameConsumerStatus status() const noexcept override {
        const std::uint8_t flags = flags_.load(std::memory_order_acquire);
        if (changeDuringSample_.exchange(false, std::memory_order_acq_rel)) sequence_.fetch_add(2u, std::memory_order_acq_rel);
        return {static_cast<bool>(flags & 1u), static_cast<bool>(flags & 2u), static_cast<bool>(flags & 4u), static_cast<bool>(flags & 8u), static_cast<bool>(flags & 16u)};
    }

    void publish(std::uint8_t flags) {
        sequence_.fetch_add(1u, std::memory_order_acq_rel);
        flags_.store(flags, std::memory_order_release);
        sequence_.fetch_add(1u, std::memory_order_acq_rel);
    }

    void setMutating(bool mutating) { changeDuringSample_.store(mutating, std::memory_order_release); }
    void setSequence(std::uint64_t sequence) { sequence_.store(sequence, std::memory_order_release); }

private:
    mutable std::atomic<std::uint64_t> sequence_{2u};
    std::atomic<std::uint8_t> flags_{};
    mutable std::atomic<bool> changeDuringSample_{};
};

}

int main() {
    using namespace Winshipping::Ps4::Game;
    NativeIngameConsumerEvidence evidence;
    assert(!evidence.snapshot().coherent());
    assert(!runtimeDisplayReady(true, true, evidence.snapshot().status));
    assert(!evidence.bind({}));

    auto source = std::make_shared<MutableSource>();
    std::weak_ptr<MutableSource> retained = source;
    assert(evidence.bind(source));
    assert(!evidence.bind(std::make_shared<MutableSource>()));
    for (const std::uint8_t flags : std::array<std::uint8_t, 5>{0u, 1u, 3u, 7u, 15u}) {
        source->publish(flags);
        const NativeIngameConsumerSample sample = evidence.snapshot();
        assert(sample.coherent() && sample.ready() == (flags == 15u));
        assert(runtimeDisplayReady(true, true, sample.status) == (flags == 15u));
    }
    const NativeIngameConsumerSample ready = evidence.snapshot();
    assert(ready.ready() && evidence.stillCurrent(ready));
    source->publish(15u);
    assert(!evidence.stillCurrent(ready));
    source->publish(31u);
    const NativeIngameConsumerSample initial = evidence.snapshot();
    assert(initial.initialReady() && evidence.stillInitialCurrent(initial));
    source->publish(31u);
    assert(!evidence.stillInitialCurrent(initial) && evidence.snapshot().initialReady());

    source->setMutating(true);
    assert(!evidence.snapshot().coherent());
    source->setSequence(0u);
    assert(!evidence.snapshot().coherent());
    source->setSequence(9u);
    assert(!evidence.snapshot().coherent());
    source->setSequence(10u);
    const NativeIngameConsumerSample stable = evidence.snapshot();
    assert(stable.ready());
    source.reset();
    assert(!retained.expired() && evidence.stillCurrent(stable));

    NativeIngameConsumerEvidence racing;
    std::atomic<bool> start{};
    bool first{};
    bool second{};
    auto firstSource = std::make_shared<MutableSource>();
    auto secondSource = std::make_shared<MutableSource>();
    std::thread firstThread([&] { while (!start.load(std::memory_order_acquire)) {} first = racing.bind(firstSource); });
    std::thread secondThread([&] { while (!start.load(std::memory_order_acquire)) {} second = racing.bind(secondSource); });
    start.store(true, std::memory_order_release);
    firstThread.join();
    secondThread.join();
    assert(first != second && racing.snapshot().coherent());
}
