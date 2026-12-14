#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

// Opt-in diagnostic counters. A retained pair is never reused even when the
// native submit fails or the adapter retained a ticket without rewriting.
struct NativeGnmBurstTrace {
    std::uint32_t magic{0x42574e47u};
    std::uint32_t version{2u};
    // 0=inactive, 1=armed, 2=waiting, 3=submitting, 4=exhausted, 5=expired.
    std::atomic<std::uint32_t> stage{};
    std::atomic<std::uint32_t> targetFrames{};
    std::atomic<std::uint64_t> firstEligibleNs{};
    std::atomic<std::uint64_t> firstAttemptNs{};
    std::atomic<std::uint64_t> lastAcceptedNs{};
    std::atomic<std::uint32_t> adapterCalls{};
    std::atomic<std::uint32_t> retainedPairs{};
    std::atomic<std::uint32_t> accepted{};
    std::atomic<std::uint32_t> rewritten{};
    std::atomic<std::uint32_t> exhausted{};
    std::atomic<std::uint32_t> delayPasses{};
    // Version 2 extension. The first 64 bytes above remain fixed for readers.
    std::atomic<std::uint64_t> lastSurfaceAddress{};
    std::atomic<std::uint64_t> lastFenceAddress{};
    std::atomic<std::uint32_t> lastHandle{};
    std::atomic<std::uint32_t> lastIndex{};
    std::atomic<std::uint64_t> surfaceAddress0{};
    std::atomic<std::uint64_t> surfaceAddress1{};
    std::atomic<std::uint32_t> surfaceHandle0{};
    std::atomic<std::uint32_t> surfaceHandle1{};
    std::atomic<std::uint32_t> surfaceGeneration0{};
    std::atomic<std::uint32_t> surfaceGeneration1{};
    std::atomic<std::uint32_t> expired{};
    std::atomic<std::uint32_t> lastPath{};
    std::atomic<std::int32_t> lastOriginalResult{};
    std::atomic<std::uint32_t> lastAdapterStage{};
    std::atomic<std::uint32_t> lastTailError{};
    std::atomic<std::uint32_t> lastPresenterError{};
    std::atomic<std::uint32_t> lastFrameError{};
    std::atomic<std::uint32_t> lastCompositorError{};
    std::atomic<std::uint32_t> lastSlotError{};
    std::atomic<std::uint32_t> lastOverlayError{};
};

static_assert(std::atomic<std::uint32_t>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free);
static_assert(offsetof(NativeGnmBurstTrace, magic) == 0u && offsetof(NativeGnmBurstTrace, version) == 4u && offsetof(NativeGnmBurstTrace, stage) == 8u);
static_assert(offsetof(NativeGnmBurstTrace, firstEligibleNs) == 16u && offsetof(NativeGnmBurstTrace, adapterCalls) == 40u && offsetof(NativeGnmBurstTrace, rewritten) == 52u && offsetof(NativeGnmBurstTrace, delayPasses) == 60u);
static_assert(offsetof(NativeGnmBurstTrace, lastSurfaceAddress) == 64u);
static_assert(sizeof(NativeGnmBurstTrace) <= 256u);

}

extern "C" Winshipping::Ps4::Ingame::NativeGnmBurstTrace winshipping_ps4_gnm_burst_trace;
