#include "platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;

bool validAttributes(const VideoOutBufferAttributes& attributes, GpuMode gpuMode) {
    if (attributes.pixelFormat != static_cast<std::int32_t>(SdrEightBitVideoOutFormat) && attributes.pixelFormat != static_cast<std::int32_t>(SdrTenBitVideoOutFormat)) return false;
    if (attributes.tilingMode != 0 && attributes.tilingMode != 1) return false;
    if (attributes.aspect != 0 || attributes.reserved[0] || attributes.reserved[1]) return false;
    if (attributes.width < 16u || attributes.width > 4096u || attributes.height < 16u || attributes.height > 4096u || attributes.pixelPitch < attributes.width || attributes.pixelPitch > 8192u) return false;
    if (attributes.pixelPitch & (attributes.tilingMode ? 7u : 127u)) return false;
    return gpuMode == GpuMode::Base || gpuMode == GpuMode::Neo;
}

std::uint64_t minimumSurfaceBytes(const VideoOutBufferAttributes& attributes) { return static_cast<std::uint64_t>(attributes.pixelPitch) * ((static_cast<std::uint64_t>(attributes.height) + 15u) & ~15ull) * 4u; }

bool validBuffer(const VerifiedVideoOutBuffer& buffer, std::uint64_t minimumBytes) { return buffer.address >= 0x10000u && buffer.address < MaximumGpuAddress && !(buffer.address & 255u) && buffer.allocationBytes >= minimumBytes && buffer.allocationBytes <= MaximumGpuAddress - buffer.address; }

bool overlaps(const VerifiedVideoOutBuffer& first, const VerifiedVideoOutBuffer& second) {
    if (first.address <= second.address) return second.address - first.address < first.allocationBytes;
    return first.address - second.address < second.allocationBytes;
}

std::uint32_t highestIndexPlusOne(std::uint32_t mask) {
    std::uint32_t count = 0;
    while (mask) {
        ++count;
        mask >>= 1u;
    }
    return count;
}

bool sameSurface(const RegisteredSurface& current, const RegisteredSurface& surface) {
    return current.generation == surface.generation && current.address == surface.address && current.allocationBytes == surface.allocationBytes && current.registeredMask == surface.registeredMask && current.bufferCount == surface.bufferCount && current.width == surface.width && current.height == surface.height && current.pixelPitch == surface.pixelPitch && current.pixelFormat == surface.pixelFormat && current.tilingMode == surface.tilingMode && current.gpuMode == surface.gpuMode && current.registrationGroup == surface.registrationGroup;
}

}

VideoOutRegistrationTracker::LifecycleLease VideoOutRegistrationTracker::lockMutation() const { return LifecycleLease(lifecycleMutex_); }

VideoOutRegistrationTracker::LifecycleLease VideoOutRegistrationTracker::tryLockMutation() const { return LifecycleLease(lifecycleMutex_, std::try_to_lock); }

VideoOutRegistrationTracker::LifecycleLease VideoOutRegistrationTracker::tryLockSubmission() const { return LifecycleLease(lifecycleMutex_, std::try_to_lock); }

bool VideoOutRegistrationTracker::beginModifiedSubmit(const LifecycleLease& lease) const {
    if (!lease.owns_lock() || lease.mutex() != &lifecycleMutex_ || modifiedSubmitActive_) return false;
    modifiedSubmitActive_ = true;
    return true;
}

void VideoOutRegistrationTracker::endModifiedSubmit(const LifecycleLease& lease) const {
    if (lease.owns_lock() && lease.mutex() == &lifecycleMutex_) modifiedSubmitActive_ = false;
}

bool VideoOutRegistrationTracker::mutationAllowed(const LifecycleLease& lease) const { return lease.owns_lock() && lease.mutex() == &lifecycleMutex_ && !modifiedSubmitActive_; }

VideoOutRegistrationTracker::Group* VideoOutRegistrationTracker::findLocked(std::int32_t handle, std::int32_t registrationGroup) {
    if (handle <= 0 || registrationGroup < 0) return nullptr;
    for (Group& group : groups_) {
        if (group.handle == handle && group.registrationGroup == registrationGroup) return &group;
    }
    return nullptr;
}

const VideoOutRegistrationTracker::Group* VideoOutRegistrationTracker::findSlotLocked(std::int32_t handle, std::uint32_t slot) const {
    if (slot >= MaximumTrackedVideoOutBuffers) return nullptr;
    const Group* match{};
    for (const Group& group : groups_) {
        if (group.handle != handle || !(group.mask & (1u << slot))) continue;
        if (match) return nullptr;
        match = &group;
    }
    return match;
}

VideoOutRegistrationTracker::Group* VideoOutRegistrationTracker::freeLocked() {
    for (Group& group : groups_) {
        if (!group.handle) return &group;
    }
    return nullptr;
}

bool VideoOutRegistrationTracker::advanceLocked() {
    if (exhausted_) return false;
    if (generation_ == std::numeric_limits<std::uint32_t>::max()) {
        exhausted_ = true;
        groups_ = {};
        return false;
    }
    ++generation_;
    return true;
}

void VideoOutRegistrationTracker::invalidateLocked(std::int32_t handle) {
    if (handle <= 0) {
        groups_ = {};
        return;
    }
    for (Group& group : groups_) {
        if (group.handle == handle) group = {};
    }
}

bool VideoOutRegistrationTracker::observeRegister(const VideoOutRegistrationObservation& observation) {
    std::lock_guard<std::mutex> lock(mutex_);
    return observeRegisterLocked(observation);
}

std::uint32_t VideoOutRegistrationTracker::beginRegister(std::int32_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!advanceLocked()) return 0;
    invalidateLocked(handle);
    return generation_;
}

bool VideoOutRegistrationTracker::observeRegisterIfCurrent(std::uint32_t epoch, const VideoOutRegistrationObservation& observation) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!epoch || exhausted_ || generation_ != epoch) return false;
    return observeRegisterLocked(observation);
}

bool VideoOutRegistrationTracker::observeRegisterLocked(const VideoOutRegistrationObservation& observation) {
    if (observation.result < 0) {
        if (advanceLocked()) invalidateLocked(observation.handle);
        return false;
    }
    if (!advanceLocked()) return false;
    if (observation.handle <= 0 || observation.startIndex < 0 || observation.count < 1 || observation.startIndex >= static_cast<std::int32_t>(MaximumTrackedVideoOutBuffers) || observation.count > static_cast<std::int32_t>(MaximumTrackedVideoOutBuffers) - observation.startIndex || !validAttributes(observation.attributes, observation.gpuMode)) {
        invalidateLocked(observation.handle);
        return false;
    }
    const std::uint64_t minimumBytes = minimumSurfaceBytes(observation.attributes);
    for (std::int32_t index = 0; index < observation.count; ++index) {
        if (!validBuffer(observation.buffers[static_cast<std::size_t>(index)], minimumBytes)) {
            invalidateLocked(observation.handle);
            return false;
        }
    }
    Group* group = findLocked(observation.handle, observation.result);
    if (!group) group = freeLocked();
    if (!group) { invalidateLocked(observation.handle); return false; }
    const std::uint32_t incomingMask = ((1u << observation.count) - 1u) << observation.startIndex;
    for (const Group& active : groups_) {
        if (!active.handle || active.handle != observation.handle || &active == group) continue;
        if (active.mask & incomingMask) { invalidateLocked(observation.handle); return false; }
        for (std::int32_t incoming = 0; incoming < observation.count; ++incoming) {
            for (std::uint32_t slot = 0; slot < MaximumTrackedVideoOutBuffers; ++slot) {
                if ((active.mask & (1u << slot)) && overlaps(observation.buffers[static_cast<std::size_t>(incoming)], active.buffers[slot])) { invalidateLocked(observation.handle); return false; }
            }
        }
    }
    Group next{};
    next.handle = observation.handle;
    next.registrationGroup = observation.result;
    next.startIndex = observation.startIndex;
    next.count = observation.count;
    next.attributes = observation.attributes;
    next.gpuMode = observation.gpuMode;
    next.generation = generation_;
    next.mask = incomingMask;
    for (std::int32_t index = 0; index < observation.count; ++index) {
        const auto slot = static_cast<std::uint32_t>(observation.startIndex + index);
        next.buffers[slot] = observation.buffers[static_cast<std::size_t>(index)];
    }
    for (std::uint32_t first = 0; first < MaximumTrackedVideoOutBuffers; ++first) {
        if (!(next.mask & (1u << first))) continue;
        for (std::uint32_t second = first + 1u; second < MaximumTrackedVideoOutBuffers; ++second) {
            if ((next.mask & (1u << second)) && overlaps(next.buffers[first], next.buffers[second])) {
                invalidateLocked(observation.handle);
                return false;
            }
        }
    }
    *group = next;
    return true;
}

void VideoOutRegistrationTracker::observeUnregister(std::int32_t result, std::int32_t handle, std::int32_t index) {
    (void) result;
    std::lock_guard<std::mutex> lock(mutex_);
    Group* group = findLocked(handle, index);
    if (!advanceLocked()) return;
    if (group) *group = {};
    else invalidateLocked(handle);
}

void VideoOutRegistrationTracker::observeClose(std::int32_t result, std::int32_t handle) {
    (void) result;
    std::lock_guard<std::mutex> lock(mutex_);
    if (advanceLocked()) invalidateLocked(handle);
}

bool VideoOutRegistrationTracker::surfaceLocked(const Group& group, std::uint32_t index, RegisteredSurface& output) {
    if (group.handle <= 0 || group.registrationGroup < 0 || !group.generation || group.startIndex < 0 || group.count < 2 || group.startIndex >= static_cast<std::int32_t>(MaximumTrackedVideoOutBuffers) || group.count > static_cast<std::int32_t>(MaximumTrackedVideoOutBuffers) - group.startIndex || index >= MaximumTrackedVideoOutBuffers || group.mask != (((1u << group.count) - 1u) << group.startIndex) || !(group.mask & (1u << index))) return false;
    const VerifiedVideoOutBuffer& buffer = group.buffers[index];
    output = {buffer.address, buffer.allocationBytes, static_cast<std::uint32_t>(group.handle), index, group.generation, group.mask, highestIndexPlusOne(group.mask), group.attributes.width, group.attributes.height, group.attributes.pixelPitch, static_cast<std::uint32_t>(group.attributes.pixelFormat), static_cast<std::uint32_t>(group.attributes.tilingMode), group.gpuMode};
    output.registrationGroup = group.registrationGroup;
    return true;
}

bool VideoOutRegistrationTracker::trySnapshot(std::uint32_t handle, std::uint32_t index, RegisteredSurface& output) const {
    if (!handle || handle > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) || index >= MaximumTrackedVideoOutBuffers) return false;
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) return false;
    const Group* group = findSlotLocked(static_cast<std::int32_t>(handle), index);
    if (!group) return false;
    RegisteredSurface candidate{};
    if (!surfaceLocked(*group, index, candidate)) return false;
    output = candidate;
    return true;
}

bool VideoOutRegistrationTracker::stillCurrent(const RegisteredSurface& surface) const {
    RegisteredSurface current{};
    if (!trySnapshot(surface.handle, surface.index, current)) return false;
    return sameSurface(current, surface);
}

bool VideoOutRegistrationTracker::stillCurrentBlocking(const RegisteredSurface& surface) const {
    if (!surface.handle || surface.handle > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) || surface.index >= MaximumTrackedVideoOutBuffers) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const Group* group = findSlotLocked(static_cast<std::int32_t>(surface.handle), surface.index);
    if (!group) return false;
    RegisteredSurface current{};
    return surfaceLocked(*group, surface.index, current) && sameSurface(current, surface);
}

std::uint64_t VideoOutRegistrationTracker::sequence() const noexcept {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || exhausted_) return 0u;
    return (static_cast<std::uint64_t>(generation_) + 1u) * 2u;
}

}
