#include "platform/ps4/game/NativeIngameConsumerSourceAdapter.hpp"

#include <limits>
#include <utility>

namespace Winshipping::Ps4::Game {
namespace {

bool stable(std::uint64_t sequence) { return sequence && !(sequence & 1u); }

bool sameStatus(const NativeIngameConsumerStatus& first, const NativeIngameConsumerStatus& second) { return first.submitCallbackInstalled == second.submitCallbackInstalled && first.surfaceRegistered == second.surfaceRegistered && first.gpuResourcesReady == second.gpuResourcesReady && first.coherentCompletionAvailable == second.coherentCompletionAvailable; }

bool sameSurface(const Ingame::RegisteredSurface& first, const Ingame::RegisteredSurface& second) { return first.address == second.address && first.allocationBytes == second.allocationBytes && first.handle == second.handle && first.index == second.index && first.generation == second.generation && first.registeredMask == second.registeredMask && first.bufferCount == second.bufferCount && first.width == second.width && first.height == second.height && first.pixelPitch == second.pixelPitch && first.pixelFormat == second.pixelFormat && first.tilingMode == second.tilingMode && first.gpuMode == second.gpuMode && first.registrationGroup == second.registrationGroup; }

}

NativeIngameConsumerSourceAdapter::NativeIngameConsumerSourceAdapter(Ingame::NativeVideoOutInstallationGate installGate, std::shared_ptr<Ingame::VideoOutRegistrationTracker> registrations, std::shared_ptr<Ingame::GnmResourceOwner> owner, std::shared_ptr<const TrustedGpuCompletionSource> completion, std::uint32_t handle, std::uint32_t index) : installGate_(std::move(installGate)), registrations_(std::move(registrations)), owner_(std::move(owner)), completion_(std::move(completion)), handle_(handle), index_(index) {}

std::shared_ptr<NativeIngameConsumerSourceAdapter> NativeIngameConsumerSourceAdapter::create(Ingame::NativeVideoOutInstallationGate installGate, std::shared_ptr<Ingame::VideoOutRegistrationTracker> registrations, std::shared_ptr<Ingame::GnmResourceOwner> owner, std::shared_ptr<const TrustedGpuCompletionSource> completion, std::uint32_t handle, std::uint32_t index) {
    if (!installGate.context || !installGate.allSlotsInstalled || !installGate.sequence || !registrations || !owner || !completion || !handle || index >= Ingame::MaximumTrackedVideoOutBuffers) return {};
    return std::shared_ptr<NativeIngameConsumerSourceAdapter>(new NativeIngameConsumerSourceAdapter(std::move(installGate), std::move(registrations), std::move(owner), std::move(completion), handle, index));
}

NativeIngameConsumerSourceAdapter::Facts NativeIngameConsumerSourceAdapter::capture() const noexcept {
    Facts facts{};
    void* context = installGate_.context.get();
    const std::uint64_t installBefore = installGate_.sequence(context);
    const std::uint64_t registrationBefore = registrations_->sequence();
    const std::uint64_t ownerBefore = owner_->sequence();
    const std::uint64_t completionBefore = completion_->sequence();
    if (!stable(installBefore) || !stable(registrationBefore) || !stable(ownerBefore) || !stable(completionBefore)) return facts;
    facts.status.submitCallbackInstalled = installGate_.allSlotsInstalled(context);
    Ingame::RegisteredSurface surface{};
    const bool registered = registrations_->trySnapshot(handle_, index_, surface);
    facts.status.surfaceRegistered = registered && registrations_->stillCurrent(surface);
    if (facts.status.surfaceRegistered) facts.surface = surface;
    facts.status.gpuResourcesReady = owner_->ready() && owner_->processLifetimePinned();
    if (facts.status.submitCallbackInstalled && facts.status.surfaceRegistered && facts.status.gpuResourcesReady) facts.status.coherentCompletionAvailable = completion_->availableFor(surface, *owner_);
    const std::uint64_t installAfter = installGate_.sequence(context);
    const std::uint64_t registrationAfter = registrations_->sequence();
    const std::uint64_t ownerAfter = owner_->sequence();
    const std::uint64_t completionAfter = completion_->sequence();
    if (installBefore != installAfter || registrationBefore != registrationAfter || ownerBefore != ownerAfter || completionBefore != completionAfter || !stable(installAfter) || !stable(registrationAfter) || !stable(ownerAfter) || !stable(completionAfter)) return {};
    if (registered && !registrations_->stillCurrent(surface)) return {};
    facts.installSequence = installAfter;
    facts.registrationSequence = registrationAfter;
    facts.ownerSequence = ownerAfter;
    facts.completionSequence = completionAfter;
    facts.valid = true;
    return facts;
}

bool NativeIngameConsumerSourceAdapter::sameFacts(const Facts& first, const Facts& second) noexcept { return first.installSequence == second.installSequence && first.registrationSequence == second.registrationSequence && first.ownerSequence == second.ownerSequence && first.completionSequence == second.completionSequence && sameStatus(first.status, second.status) && sameSurface(first.surface, second.surface); }

NativeIngameConsumerSourceAdapter::Published NativeIngameConsumerSourceAdapter::publish(const Facts& facts) const noexcept {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) return {};
    if (!facts.valid) {
        if (lastValid_) {
            if (epoch_ > std::numeric_limits<std::uint64_t>::max() - 2u) return {};
            epoch_ += 2u;
            lastValid_ = false;
        }
        return {};
    }
    if (!lastValid_ || !sameFacts(last_, facts)) {
        if (epoch_ > std::numeric_limits<std::uint64_t>::max() - 2u) return {};
        epoch_ += 2u;
        last_ = facts;
        lastValid_ = true;
    }
    return {facts.status, epoch_};
}

NativeIngameConsumerSourceAdapter::Published NativeIngameConsumerSourceAdapter::snapshot() const noexcept { return publish(capture()); }

std::uint64_t NativeIngameConsumerSourceAdapter::sequence() const noexcept { return snapshot().sequence; }

NativeIngameConsumerStatus NativeIngameConsumerSourceAdapter::status() const noexcept { return snapshot().status; }

}
