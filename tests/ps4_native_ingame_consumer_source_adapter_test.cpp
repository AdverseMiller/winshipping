#include "platform/ps4/game/NativeIngameConsumerSourceAdapter.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>

using namespace Winshipping::Ps4::Game;
using namespace Winshipping::Ps4::Ingame;

namespace {

struct Pool {
    unsigned next{};

    static std::int32_t allocate(void* context, std::size_t, std::size_t, GnmDirectMemoryType, std::uint64_t& offset) {
        auto& self = *static_cast<Pool*>(context);
        offset = 0x200000u + static_cast<std::uint64_t>(self.next++) * 0x1000000u;
        return 0;
    }

    static std::int32_t map(void*, void** output, std::size_t, std::uint32_t, std::uint64_t offset, std::size_t) { *output = reinterpret_cast<void*>(static_cast<std::uintptr_t>(offset + 0x10000000u)); return 0; }
    static bool verify(void*, void*, std::size_t, std::uint32_t) { return true; }
    static std::int32_t unmap(void*, void*, std::size_t) { return 0; }
    static std::int32_t release(void*, std::uint64_t, std::size_t) { return 0; }
    static bool verifyPublish(void*, const GnmMemoryView&) { return true; }
    static void flush(void*) {}

    GnmMemoryOps memoryOps() { return {this, nullptr, allocate, map, verify, unmap, release}; }
    GnmPublishOps publishOps() { return {this, verifyPublish, flush}; }
};

struct InstallFixture {
    std::atomic<std::uint64_t> epoch{2u};
    std::atomic<bool> installed{};

    static bool allSlotsInstalled(void* context) noexcept { return static_cast<InstallFixture*>(context)->installed.load(std::memory_order_acquire); }
    static std::uint64_t sequence(void* context) noexcept { return static_cast<InstallFixture*>(context)->epoch.load(std::memory_order_acquire); }
    void set(bool value) {
        epoch.fetch_add(1u, std::memory_order_acq_rel);
        installed.store(value, std::memory_order_release);
        epoch.fetch_add(1u, std::memory_order_release);
    }
};

// Synthetic fixture only: it is not a hardware GPU completion attestor.
class SyntheticCompletion final : public TrustedGpuCompletionSource {
public:
    std::uint64_t sequence() const noexcept override { return epoch_.load(std::memory_order_acquire); }
    bool availableFor(const RegisteredSurface& surface, const GnmResourceOwner& owner) const noexcept override {
        if (mutateOnRead_.exchange(false, std::memory_order_acq_rel)) epoch_.fetch_add(2u, std::memory_order_acq_rel);
        return available_.load(std::memory_order_acquire) && owner.processLifetimePinned() && surface.handle == 3u && surface.index == 0u && surface.generation != 0u;
    }
    void set(bool value) {
        epoch_.fetch_add(1u, std::memory_order_acq_rel);
        available_.store(value, std::memory_order_release);
        epoch_.fetch_add(1u, std::memory_order_release);
    }
    void mutateDuringRead() { mutateOnRead_.store(true, std::memory_order_release); }

private:
    mutable std::atomic<std::uint64_t> epoch_{2u};
    std::atomic<bool> available_{};
    mutable std::atomic<bool> mutateOnRead_{};
};

VideoOutRegistrationObservation registration() {
    VideoOutRegistrationObservation observation{};
    observation.handle = 3;
    observation.count = 2;
    observation.attributes = {static_cast<std::int32_t>(SdrTenBitVideoOutFormat), 0, 0, 1920u, 1080u, 1920u, {0u, 0u}};
    observation.gpuMode = GpuMode::Base;
    observation.buffers[0] = {0x20c0000000ull, 0x800000ull};
    observation.buffers[1] = {0x20c1000000ull, 0x800000ull};
    return observation;
}

}

int main() {
    Pool pool;
    auto registrations = std::make_shared<VideoOutRegistrationTracker>();
    auto owner = std::make_shared<GnmResourceOwner>(pool.memoryOps(), pool.publishOps());
    auto install = std::make_shared<InstallFixture>();
    auto completion = std::make_shared<SyntheticCompletion>();
    const NativeVideoOutInstallationGate gate{install, InstallFixture::allSlotsInstalled, InstallFixture::allSlotsInstalled, InstallFixture::sequence};
    assert(!NativeIngameConsumerSourceAdapter::create({}, registrations, owner, completion, 3u, 0u));
    assert(!NativeIngameConsumerSourceAdapter::create(gate, registrations, owner, {}, 3u, 0u));
    assert(!NativeIngameConsumerSourceAdapter::create(gate, registrations, owner, completion, 0u, 0u));
    assert(!NativeIngameConsumerSourceAdapter::create(gate, registrations, owner, completion, 3u, MaximumTrackedVideoOutBuffers));
    auto source = NativeIngameConsumerSourceAdapter::create(gate, registrations, owner, completion, 3u, 0u);
    assert(source);
    NativeIngameConsumerEvidence evidence;
    assert(evidence.bind(source));
    assert(!evidence.snapshot().ready());
    const std::uint64_t beforeOwner = owner->sequence();
    assert(owner->acquire({0x200000u, 0x2000u, 0x1000u, 0x8000u}) == GnmMemoryError::None && owner->ready() && owner->sequence() > beforeOwner);
    assert(owner->pinProcessLifetime() && owner->processLifetimePinned());
    assert(registrations->observeRegister(registration()));
    install->set(true);
    NativeIngameConsumerSample withoutCompletion = evidence.snapshot();
    assert(!withoutCompletion.ready() && withoutCompletion.status.submitCallbackInstalled && withoutCompletion.status.surfaceRegistered && withoutCompletion.status.gpuResourcesReady && !withoutCompletion.status.coherentCompletionAvailable);
    completion->set(true);
    NativeIngameConsumerSample ready = evidence.snapshot();
    assert(ready.ready() && evidence.stillCurrent(ready) && runtimeDisplayReady(true, true, ready.status));
    const std::uint64_t beforePin = owner->sequence();
    assert(owner->pinProcessLifetime() && owner->sequence() > beforePin && !evidence.stillCurrent(ready));
    ready = evidence.snapshot();
    registrations->observeUnregister(0, 3, 0);
    assert(!evidence.stillCurrent(ready) && !evidence.snapshot().ready());
    assert(registrations->observeRegister(registration()));
    ready = evidence.snapshot();
    assert(ready.ready());
    install->set(false);
    assert(!evidence.stillCurrent(ready) && !evidence.snapshot().ready());
    install->set(true);
    ready = evidence.snapshot();
    assert(ready.ready());
    completion->set(false);
    assert(!evidence.stillCurrent(ready) && !evidence.snapshot().ready());
    completion->set(true);
    ready = evidence.snapshot();
    assert(ready.ready());
    completion->mutateDuringRead();
    assert(!evidence.snapshot().coherent());
    assert(evidence.snapshot().ready());
}
