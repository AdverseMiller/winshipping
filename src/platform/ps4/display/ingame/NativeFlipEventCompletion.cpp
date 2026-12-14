#include "platform/ps4/display/ingame/NativeFlipEventCompletion.hpp"

#include <cstring>
#include <limits>
#include <utility>

namespace Winshipping::Ps4::Ingame {
namespace {

std::int64_t signedFlipArg(std::uint64_t value) {
    std::int64_t result{};
    std::memcpy(&result, &value, sizeof(result));
    return result;
}

bool validStatus(const NativeFlipStatus& status) { return status.currentBuffer >= -1 && status.currentBuffer < 16 && status.gpuPending >= 0 && status.flipPending >= 0; }

bool validOps(const NativeFlipEventOps& ops) { return ops.createQueue && ops.addFlipEvent && ops.deleteFlipEvent && ops.deleteQueue && ops.pollEvent && ops.readStatus; }

}

NativeFlipEventSample classifyNativeVideoOutEventId(std::int32_t eventId) {
    if (eventId == 0) return NativeFlipEventSample::Signaled;
    return eventId >= 0 ? NativeFlipEventSample::None : NativeFlipEventSample::Error;
}

NativeFlipEventCompletion::~NativeFlipEventCompletion() {
    NativeFlipEventOps ops{};
    std::uint64_t queue{};
    std::uint32_t handle{};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == State::Empty) return;
        ops = ops_;
        queue = queue_;
        handle = handle_;
        state_ = State::Empty;
    }
    ops.deleteFlipEvent(ops.context, queue, handle);
    ops.deleteQueue(ops.context, queue);
}

bool NativeFlipEventCompletion::arm(std::uint32_t handle, std::uint64_t registrationGeneration, NativeFlipStatus initialStatus, NativeFlipEventOps ops) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Empty || !handle || !registrationGeneration || !validStatus(initialStatus) || !validOps(ops)) return false;
    std::uint64_t queue{};
    if (!ops.createQueue(ops.context, queue) || !queue) return false;
    if (!ops.addFlipEvent(ops.context, queue, handle)) {
        ops.deleteQueue(ops.context, queue);
        return false;
    }
    ops_ = ops;
    queue_ = queue;
    handle_ = handle;
    registrationGeneration_ = registrationGeneration;
    latest_ = initialStatus;
    latestConsumed_ = {};
    eventSerial_ = 0u;
    lastPollFault_ = NativeFlipPollFault::None;
    state_ = State::Ready;
    return true;
}

bool NativeFlipEventCompletion::resetUnsubmitted() {
    NativeFlipEventOps ops{};
    std::uint64_t queue{};
    std::uint32_t handle{};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ == State::Empty) return true;
        if (state_ != State::Ready && state_ != State::Ambiguous) return false;
        if (pending_.ticket.sequence || submittedNs_ || completed_) return false;
        ops = ops_;
        queue = queue_;
        handle = handle_;
        ops_ = {};
        queue_ = 0u;
        handle_ = 0u;
        registrationGeneration_ = 0u;
        latest_ = {};
        latestConsumed_ = {};
        eventSerial_ = 0u;
        lastPollFault_ = NativeFlipPollFault::None;
        state_ = State::Empty;
    }
    ops.deleteFlipEvent(ops.context, queue, handle);
    ops.deleteQueue(ops.context, queue);
    return true;
}

bool NativeFlipEventCompletion::readyForSubmit() const {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    return lock.owns_lock() && state_ == State::Ready;
}

bool NativeFlipEventCompletion::samePending(const GnmCompletionIdentity& identity) const { return sameGnmCompletionIdentity(pending_, identity); }

bool NativeFlipEventCompletion::beginSubmit(const GnmCompletionIdentity& identity, std::uint64_t submittedNs) {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock() || state_ != State::Ready || !submittedNs || identity.surface.handle != handle_ || identity.surface.generation != registrationGeneration_ || identity.surface.index >= 16u || !identity.ticket.sequence || !identity.frameSequence) return false;
    const std::int64_t flipArg = signedFlipArg(identity.flipArg);
    if (flipArg <= latest_.flipArg || flipArg < 0) return false;
    pending_ = identity;
    submittedNs_ = submittedNs;
    submitBaselineSerial_ = eventSerial_;
    state_ = State::Attempting;
    return true;
}

bool NativeFlipEventCompletion::noteAccepted(const GnmCompletionIdentity& identity) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Attempting || !samePending(identity)) {
        if (state_ == State::Attempting) { state_ = State::Ambiguous; lastPollFault_ = NativeFlipPollFault::Rejected; }
        return false;
    }
    state_ = State::Pending;
    return true;
}

bool NativeFlipEventCompletion::noteRejected(const GnmCompletionIdentity& identity) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Attempting || !samePending(identity)) {
        if (state_ == State::Attempting) { state_ = State::Ambiguous; lastPollFault_ = NativeFlipPollFault::Rejected; }
        return false;
    }
    state_ = State::Ambiguous;
    lastPollFault_ = NativeFlipPollFault::Rejected;
    return true;
}

NativeFlipPollResult NativeFlipEventCompletion::poll(std::uint64_t observedNs) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == State::Empty) return NativeFlipPollResult::NotArmed;
    if (state_ == State::Ambiguous) return NativeFlipPollResult::Ambiguous;
    if (state_ == State::Attempting) return NativeFlipPollResult::InFlight;
    NativeFlipEventRecord eventRecord{};
    const NativeFlipEventSample event = ops_.pollEvent(ops_.context, queue_, eventRecord);
    if (event == NativeFlipEventSample::None) return NativeFlipPollResult::NoEvent;
    if (event == NativeFlipEventSample::Error) {
        lastPollFault_ = NativeFlipPollFault::EventError;
        if (state_ == State::Ready) return NativeFlipPollResult::NoEvent;
        state_ = State::Ambiguous;
        completed_.reset();
        return NativeFlipPollResult::Ambiguous;
    }
    if (eventSerial_ == std::numeric_limits<std::uint64_t>::max()) {
        lastPollFault_ = NativeFlipPollFault::EventSerialExhausted;
        state_ = State::Ambiguous;
        completed_.reset();
        return NativeFlipPollResult::Ambiguous;
    }
    latestConsumed_ = {++eventSerial_, eventRecord.flipArg, handle_, registrationGeneration_};
    lastPollFault_ = NativeFlipPollFault::None;
    NativeFlipStatus status{};
    if (!ops_.readStatus(ops_.context, handle_, status)) {
        lastPollFault_ = NativeFlipPollFault::StatusReadFailed;
        state_ = State::Ambiguous;
        completed_.reset();
        return NativeFlipPollResult::Ambiguous;
    }
    if (!validStatus(status)) {
        lastPollFault_ = NativeFlipPollFault::StatusInvalid;
        state_ = State::Ambiguous;
        completed_.reset();
        return NativeFlipPollResult::Ambiguous;
    }
    if (state_ == State::Ready || state_ == State::Completed) {
        latest_ = status;
        return NativeFlipPollResult::BaselineUpdated;
    }
    latest_ = status;
    const std::int64_t expectedArg = signedFlipArg(pending_.flipArg);
    if (eventRecord.flipArg < expectedArg) return NativeFlipPollResult::Waiting;
    if (eventRecord.flipArg > expectedArg || eventSerial_ <= submitBaselineSerial_ || status.flipArg < expectedArg || !observedNs || observedNs < submittedNs_ || (status.flipArg == expectedArg && status.currentBuffer != static_cast<std::int32_t>(pending_.surface.index))) {
        lastPollFault_ = NativeFlipPollFault::CandidateMismatch;
        state_ = State::Ambiguous;
        return NativeFlipPollResult::Ambiguous;
    }
    completed_ = NativeFlipCompletionCandidate{pending_, handle_, registrationGeneration_, eventSerial_, eventRecord.flipArg, static_cast<std::int32_t>(pending_.surface.index), status.currentBuffer, submittedNs_, observedNs};
    state_ = State::Completed;
    return NativeFlipPollResult::Candidate;
}

NativeFlipPollFault NativeFlipEventCompletion::lastPollFault() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastPollFault_;
}

std::optional<NativeFlipCompletionCandidate> NativeFlipEventCompletion::takeCompletion(const GnmCompletionIdentity& identity) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Completed || !completed_ || !sameGnmCompletionIdentity(completed_->identity, identity)) return std::nullopt;
    const auto result = std::move(completed_);
    completed_.reset();
    pending_ = {};
    submittedNs_ = 0u;
    submitBaselineSerial_ = 0u;
    state_ = State::Ready;
    return result;
}

std::optional<NativeFlipStatus> NativeFlipEventCompletion::latestStatus() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == State::Empty) return std::nullopt;
    return latest_;
}

std::optional<NativeConsumedFlipEvent> NativeFlipEventCompletion::latestConsumedEvent() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == State::Empty || !latestConsumed_.serial) return std::nullopt;
    return latestConsumed_;
}

void NativeFlipEventCompletion::invalidate() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Empty) {
        state_ = State::Ambiguous;
        completed_.reset();
    }
}

}
