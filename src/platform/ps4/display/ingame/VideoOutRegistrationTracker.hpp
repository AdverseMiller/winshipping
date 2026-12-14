#pragma once

#include "platform/ps4/display/ingame/CompositorPlan.hpp"

#include <array>
#include <cstdint>
#include <mutex>

namespace Winshipping::Ps4::Ingame {

constexpr std::uint32_t MaximumTrackedVideoOutBuffers = 8;

struct VideoOutBufferAttributes {
    std::int32_t pixelFormat{};
    std::int32_t tilingMode{};
    std::int32_t aspect{};
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t pixelPitch{};
    std::array<std::uint64_t, 2> reserved{};
};

// The caller must verify that allocationBytes describes a mapped, GPU-writable allocation.
struct VerifiedVideoOutBuffer {
    std::uint64_t address{};
    std::uint64_t allocationBytes{};
};

struct VideoOutRegistrationObservation {
    std::int32_t result{};
    std::int32_t handle{};
    std::int32_t startIndex{};
    std::int32_t count{};
    VideoOutBufferAttributes attributes{};
    GpuMode gpuMode{GpuMode::Unknown};
    std::array<VerifiedVideoOutBuffer, MaximumTrackedVideoOutBuffers> buffers{};
};

// Receives the result of the original VideoOut call. It never invokes that call or writes video memory.
class VideoOutRegistrationTracker {
public:
    using LifecycleLease = std::unique_lock<std::recursive_mutex>;

    // Native VideoOut mutations hold this lock from before their original call
    // through the tracker update. A rewritten GNM submit holds it through its
    // original call, excluding mutations on other threads during that window.
    // Native callbacks use the nonblocking lease and reject a conflicting
    // mutation so an original submit waiting on another thread cannot deadlock.
    LifecycleLease lockMutation() const;
    LifecycleLease tryLockMutation() const;
    LifecycleLease tryLockSubmission() const;
    // A modified GNM call may recursively invoke VideoOut on its own thread.
    // With the lifecycle lease held, mark only that native call as active and
    // reject nested VideoOut mutation before either the original call or a
    // tracker invalidation. Cross-thread mutations fail while the lease is held.
    bool beginModifiedSubmit(const LifecycleLease& lease) const;
    void endModifiedSubmit(const LifecycleLease& lease) const;
    bool mutationAllowed(const LifecycleLease& lease) const;
    bool observeRegister(const VideoOutRegistrationObservation& observation);
    // A native callback invalidates old state before forwarding the call, then
    // publishes only if no later callback changed the registration epoch.
    std::uint32_t beginRegister(std::int32_t handle);
    bool observeRegisterIfCurrent(std::uint32_t epoch, const VideoOutRegistrationObservation& observation);
    void observeUnregister(std::int32_t result, std::int32_t handle, std::int32_t index);
    void observeClose(std::int32_t result, std::int32_t handle);
    bool trySnapshot(std::uint32_t handle, std::uint32_t index, RegisteredSurface& output) const;
    bool stillCurrent(const RegisteredSurface& surface) const;
    // Worker-only check. It waits for a concurrent VideoOut registration update
    // instead of treating try-lock contention as a changed surface.
    bool stillCurrentBlocking(const RegisteredSurface& surface) const;
    // Every registration mutation advances this process-wide generation.
    // Zero means a concurrent mutation or exhausted generation: fail closed.
    std::uint64_t sequence() const noexcept;

private:
    struct Group {
        std::int32_t handle{};
        std::int32_t registrationGroup{-1};
        std::int32_t startIndex{};
        std::int32_t count{};
        VideoOutBufferAttributes attributes{};
        GpuMode gpuMode{GpuMode::Unknown};
        std::array<VerifiedVideoOutBuffer, MaximumTrackedVideoOutBuffers> buffers{};
        std::uint32_t mask{};
        std::uint32_t generation{};
    };

    Group* findLocked(std::int32_t handle, std::int32_t registrationGroup);
    const Group* findSlotLocked(std::int32_t handle, std::uint32_t slot) const;
    Group* freeLocked();
    bool advanceLocked();
    bool observeRegisterLocked(const VideoOutRegistrationObservation& observation);
    void invalidateLocked(std::int32_t handle);
    static bool surfaceLocked(const Group& group, std::uint32_t index, RegisteredSurface& output);

    mutable std::recursive_mutex lifecycleMutex_;
    mutable bool modifiedSubmitActive_{};
    mutable std::mutex mutex_;
    std::array<Group, 4> groups_{};
    std::uint32_t generation_{};
    bool exhausted_{};
};

}
