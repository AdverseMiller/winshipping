#include "platform/ps4/display/ingame/NativeGnmTerminalFence.hpp"

#include <cstdint>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;

bool validReads(NativeGnmTerminalReadOps reads) { return reads.cpuReadable && reads.readAcquire32; }

}

NativeGnmTerminalFence::NativeGnmTerminalFence(GnmMemoryOps memoryOps) : lease_(memoryOps) {}

GnmMemoryError NativeGnmTerminalFence::acquire() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Empty) return GnmMemoryError::AlreadyAllocated;
    const GnmMemoryError result = lease_.acquire({GnmMemoryKind::Direct, GnmMemoryPageBytes, GnmMemoryPageBytes, GnmDirectMemoryType::Onion});
    if (result == GnmMemoryError::None || lease_.active()) state_ = State::Ready;
    return result;
}

GnmMemoryError NativeGnmTerminalFence::releaseBeforeArm() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Ready) return state_ == State::Empty ? GnmMemoryError::NotAllocated : GnmMemoryError::GpuWorkPending;
    const GnmMemoryError result = lease_.release(true);
    if (result == GnmMemoryError::None) state_ = State::Empty;
    return result;
}

GnmMemoryView NativeGnmTerminalFence::view() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_ == State::Empty ? GnmMemoryView{} : lease_.view();
}

bool NativeGnmTerminalFence::validLease(const GnmCompletionBinding& binding) const {
    if (!lease_.mappedAs(GnmMemoryKind::Direct, GnmDirectMemoryType::Onion)) return false;
    const GnmMemoryView mapped = lease_.view();
    const std::uintptr_t cpu = reinterpret_cast<std::uintptr_t>(mapped.cpuAddress);
    return mapped.cpuAddress && cpu >= 0x10000u && cpu < MaximumGpuAddress && !(cpu & 3u) && mapped.gpuAddress == binding.terminalFenceAddress && mapped.requestedBytes >= sizeof(std::uint32_t) && mapped.usableBytes >= mapped.requestedBytes && mapped.usableBytes <= MaximumGpuAddress - mapped.gpuAddress && mapped.usableBytes <= std::numeric_limits<std::uintptr_t>::max() - cpu;
}

NativeGnmTerminalReadings NativeGnmTerminalFence::readTwice(NativeGnmTerminalReadOps reads) const {
    if (!validReads(reads)) return {NativeGnmTerminalReadError::InvalidSource, 0u, 0u};
    if (!validLease(binding_)) return {NativeGnmTerminalReadError::MappingChanged, 0u, 0u};
    const auto* address = static_cast<const std::uint32_t*>(lease_.view().cpuAddress);
    if (!reads.cpuReadable(reads.context, address, sizeof(std::uint32_t))) return {NativeGnmTerminalReadError::Unreadable, 0u, 0u};
    std::uint32_t first{};
    std::uint32_t second{};
    if (!reads.readAcquire32(reads.context, address, first) || !reads.readAcquire32(reads.context, address, second)) return {NativeGnmTerminalReadError::ReadFailed, 0u, 0u};
    if (!reads.cpuReadable(reads.context, address, sizeof(std::uint32_t)) || !validLease(binding_)) return {NativeGnmTerminalReadError::MappingChanged, 0u, 0u};
    if (first != second) return {NativeGnmTerminalReadError::Unstable, first, second};
    return {NativeGnmTerminalReadError::None, first, second};
}

bool NativeGnmTerminalFence::arm(GnmCompletionBinding& binding, NativeGnmTerminalReadOps reads) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ != State::Ready || !validReads(reads) || !validLease(binding) || binding.terminalToken <= lastArmedToken_) return false;
    binding_ = binding;
    const NativeGnmTerminalReadings initial = readTwice(reads);
    if (!initial.tokenObserved() || initial.first == binding.terminalToken) return false;
    GnmCompletionBinding candidate = binding;
    candidate.preSubmitFenceValue = initial.first;
    GnmCompletionProtocol validator;
    if (!validator.arm(candidate)) return false;
    binding_ = candidate;
    binding = candidate;
    lastArmedToken_ = candidate.terminalToken;
    state_ = State::Armed;
    return true;
}

bool NativeGnmTerminalFence::cancelBeforeAttempt() {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ != State::Armed) return false;
    binding_ = {};
    state_ = State::Ready;
    return true;
}

std::optional<GnmCompletionBinding> NativeGnmTerminalFence::snapshotBinding() const {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ == State::Empty || state_ == State::Ready) return std::nullopt;
    return binding_;
}

bool NativeGnmTerminalFence::markSubmissionAttempted(NativeGnmTerminalReadOps reads) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ != State::Armed) return false;
    const NativeGnmTerminalReadings initial = readTwice(reads);
    if (!initial.tokenObserved() || initial.first != binding_.preSubmitFenceValue) { state_ = State::Failed; return false; }
    state_ = State::Attempted;
    return true;
}

bool NativeGnmTerminalFence::markOriginalReturned(bool accepted) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ != State::Attempted) return false;
    state_ = accepted ? State::Returned : State::Failed;
    return accepted;
}

NativeGnmTerminalReadings NativeGnmTerminalFence::sampleAfterReturn(NativeGnmTerminalReadOps reads) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ != State::Returned) return {NativeGnmTerminalReadError::InvalidState, 0u, 0u};
    const NativeGnmTerminalReadings sample = readTwice(reads);
    if (sample.error != NativeGnmTerminalReadError::None) return sample;
    if (sample.first != binding_.terminalToken) return {NativeGnmTerminalReadError::Pending, sample.first, sample.second};
    state_ = State::Observed;
    return sample;
}

bool NativeGnmTerminalFence::resetAfterVerifiedTerminal(const GnmTerminalCompletionProof& proof) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ != State::Observed || !proof.matches(binding_) || !validLease(binding_)) return false;
    binding_ = {};
    state_ = State::Ready;
    return true;
}

}
