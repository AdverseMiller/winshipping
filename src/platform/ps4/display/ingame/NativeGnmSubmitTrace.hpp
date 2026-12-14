#pragma once

#include "platform/ps4/display/ingame/GnmSubmitAdapter.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace Winshipping::Ps4::Ingame {

inline constexpr std::size_t NativeGnmSubmitTraceCapacity = 4u;
inline constexpr std::size_t NativeGnmTerminalTailWords = 64u;

enum class NativeGnmDispatchStage : std::uint8_t { NotReached, MissingOriginal, GateUnavailable, FrameUnavailable, SurfaceUnavailable, OwnerUnavailable, DispatchBusy, TerminalSetupUnavailable, AdapterCalled };

struct NativeGnmSubmitTraceTail {
    std::uint64_t bufferAddress{};
    std::uint64_t tailAddress{};
    std::uint32_t byteCount{};
    std::uint32_t header{};
    std::uint32_t marker{};
    std::array<std::uint32_t, 5> terminalWords{};
    bool readable{};
    std::array<std::uint32_t, NativeGnmTerminalTailWords> fullWords{};
    bool fullReadable{};
};

struct NativeGnmSubmitTraceRecord {
    std::uint32_t sequence{};
    std::uint32_t count{};
    std::uint32_t handle{};
    std::uint32_t index{};
    std::uint32_t flipMode{};
    std::int32_t originalResult{};
    GnmSubmitAdapterPath path{GnmSubmitAdapterPath::MissingOriginal};
    NativeGnmDispatchStage dispatchStage{NativeGnmDispatchStage::NotReached};
    GnmSubmitAdapterDiagnostic adapter{};
    std::uint8_t entryState{};
    std::uint8_t exitState{};
    bool holdsTicket{};
    NativeGnmSubmitTraceTail before{};
    NativeGnmSubmitTraceTail after{};
};

inline bool captureNativeGnmSubmitTraceTail(const GnmSubmitCall& call, GnmSubmitReadOps reads, NativeGnmSubmitTraceTail& output, bool captureFull = false) {
    output = {};
    if (!reads.read || !call.count || call.count > MaximumIntegratedBuffers || !call.direct || !call.directBytes) return false;
    constexpr std::uintptr_t limit = static_cast<std::uintptr_t>(1ull << 48);
    const std::uintptr_t pointerBase = reinterpret_cast<std::uintptr_t>(call.direct);
    const std::uintptr_t sizeBase = reinterpret_cast<std::uintptr_t>(call.directBytes);
    const std::uintptr_t index = call.count - 1u;
    if (pointerBase < 0x10000u || sizeBase < 0x10000u || pointerBase > limit - sizeof(void*) || sizeBase > limit - sizeof(std::uint32_t) || index > (limit - pointerBase - sizeof(void*)) / sizeof(void*) || index > (limit - sizeBase - sizeof(std::uint32_t)) / sizeof(std::uint32_t)) return false;
    void* command{};
    std::uint32_t bytes{};
    if (!reads.read(reads.context, reinterpret_cast<const void*>(pointerBase + index * sizeof(void*)), &command, sizeof(command)) || !reads.read(reads.context, reinterpret_cast<const void*>(sizeBase + index * sizeof(std::uint32_t)), &bytes, sizeof(bytes))) return false;
    output.bufferAddress = reinterpret_cast<std::uintptr_t>(command);
    output.byteCount = bytes;
    const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(command);
    if (begin < 0x10000u || begin >= limit || bytes < NativeGnmTerminalTailWords * sizeof(std::uint32_t) || bytes > MaximumIntegratedCommandBytes || (bytes & 3u) || bytes > limit - begin) return false;
    output.tailAddress = begin + bytes - NativeGnmTerminalTailWords * sizeof(std::uint32_t);
    std::array<std::uint32_t, 7> words{};
    if (captureFull) {
        if (reads.read(reads.context, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(output.tailAddress)), output.fullWords.data(), sizeof(output.fullWords))) {
            for (std::size_t index = 0; index < words.size(); ++index) words[index] = output.fullWords[index];
            output.fullReadable = true;
        } else {
            output.fullWords.fill(0u);
            if (!reads.read(reads.context, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(output.tailAddress)), words.data(), sizeof(words))) return false;
        }
    } else if (!reads.read(reads.context, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(output.tailAddress)), words.data(), sizeof(words))) return false;
    output.header = words[0];
    output.marker = words[1];
    for (std::size_t index = 0; index < output.terminalWords.size(); ++index) output.terminalWords[index] = words[index + 2u];
    output.readable = true;
    return true;
}

struct NativeGnmSubmitTraceSlot {
    void publish(const NativeGnmSubmitTraceRecord& record) noexcept {
        record_ = record;
        phase_.store(2u, std::memory_order_release);
    }

    bool snapshot(NativeGnmSubmitTraceRecord& output) const noexcept {
        if (phase_.load(std::memory_order_acquire) != 2u) return false;
        output = record_;
        return true;
    }

    bool takeForLog(NativeGnmSubmitTraceRecord& output) noexcept {
        if (!snapshot(output)) return false;
        bool pending = false;
        return logged_.compare_exchange_strong(pending, true, std::memory_order_acq_rel, std::memory_order_acquire);
    }

    std::atomic<std::uint8_t> phase_{0u};
    std::atomic<bool> logged_{false};
    NativeGnmSubmitTraceRecord record_{};
};

struct NativeGnmSubmitTrace {
    NativeGnmSubmitTraceSlot* begin(std::uint32_t& sequence) noexcept {
        std::uint32_t next = claimed_.load(std::memory_order_relaxed);
        while (next < slots_.size()) {
            if (claimed_.compare_exchange_weak(next, next + 1u, std::memory_order_acq_rel, std::memory_order_relaxed)) {
                sequence = next + 1u;
                return &slots_[next];
            }
        }
        sequence = 0u;
        return nullptr;
    }

    bool snapshot(std::size_t index, NativeGnmSubmitTraceRecord& output) const noexcept { return index < slots_.size() && slots_[index].snapshot(output); }

    template <typename Log> void drain(Log&& log) {
        for (auto& slot : slots_) {
            NativeGnmSubmitTraceRecord record{};
            if (slot.takeForLog(record)) log(record);
        }
    }

    std::atomic<std::uint32_t> claimed_{0u};
    std::array<NativeGnmSubmitTraceSlot, NativeGnmSubmitTraceCapacity> slots_{};
};

static_assert(std::is_standard_layout_v<NativeGnmSubmitTraceRecord>);
static_assert(std::is_standard_layout_v<NativeGnmSubmitTraceSlot>);
static_assert(std::is_standard_layout_v<NativeGnmSubmitTrace>);
static_assert(sizeof(NativeGnmSubmitTraceTail) == 312u);
static_assert(offsetof(NativeGnmSubmitTraceTail, readable) == 48u);
static_assert(offsetof(NativeGnmSubmitTraceTail, fullWords) == 52u);
static_assert(offsetof(NativeGnmSubmitTraceTail, fullReadable) == 308u);
static_assert(offsetof(NativeGnmSubmitTraceRecord, before) == 56u);
static_assert(offsetof(NativeGnmSubmitTraceRecord, after) == 368u);
static_assert(sizeof(NativeGnmSubmitTraceSlot) == 688u);
static_assert(offsetof(NativeGnmSubmitTrace, slots_) == 8u);
static_assert(sizeof(NativeGnmSubmitTrace) == 2760u);
static_assert(std::atomic<std::uint8_t>::is_always_lock_free);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(std::atomic<bool>::is_always_lock_free);

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeGnmSubmitTrace winshipping_ps4_gnm_submit_trace;
