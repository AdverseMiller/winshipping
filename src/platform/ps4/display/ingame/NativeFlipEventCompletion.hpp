#pragma once

#include "platform/ps4/display/ingame/GnmCompletionProtocol.hpp"

#include <cstdint>
#include <mutex>
#include <optional>

namespace Winshipping::Ps4::Ingame {

struct NativeFlipStatus {
    // VideoOut's `num` is a queue count and is not a monotonic flip serial.
    std::uint64_t flipCount{};
    std::int64_t flipArg{};
    std::int32_t currentBuffer{-1};
    std::int32_t gpuPending{};
    std::int32_t flipPending{};
};

enum class NativeFlipEventSample : std::uint8_t { None, Signaled, Error };

// VideoOut maps kernel flip ident 6 to public event ID 0; negative values are errors.
NativeFlipEventSample classifyNativeVideoOutEventId(std::int32_t eventId);

struct NativeFlipEventRecord {
    std::int64_t flipArg{};
};

struct NativeConsumedFlipEvent {
    std::uint64_t serial{};
    std::int64_t flipArg{};
    std::uint32_t handle{};
    std::uint64_t registrationGeneration{};
};

struct NativeFlipEventOps {
    void* context{};
    bool (*createQueue)(void*, std::uint64_t&){};
    bool (*addFlipEvent)(void*, std::uint64_t, std::uint32_t){};
    void (*deleteFlipEvent)(void*, std::uint64_t, std::uint32_t){};
    void (*deleteQueue)(void*, std::uint64_t){};
    NativeFlipEventSample (*pollEvent)(void*, std::uint64_t, NativeFlipEventRecord&){};
    bool (*readStatus)(void*, std::uint32_t, NativeFlipStatus&){};
};

struct NativeFlipCompletionCandidate {
    GnmCompletionIdentity identity{};
    std::uint32_t handle{};
    std::uint64_t registrationGeneration{};
    // Locally counted consumed equeue event, independent of VideoOut status.num.
    std::uint64_t eventSerial{};
    std::int64_t flipArg{};
    // The exact submitted buffer index; currentBuffer may belong to a later flip.
    std::int32_t index{-1};
    std::int32_t statusCurrentBuffer{-1};
    std::uint64_t submittedNs{};
    std::uint64_t observedNs{};
};

enum class NativeFlipPollResult : std::uint8_t { NotArmed, InFlight, NoEvent, BaselineUpdated, Waiting, Candidate, Ambiguous };
enum class NativeFlipPollFault : std::uint8_t { None, EventError, EventSerialExhausted, StatusReadFailed, StatusInvalid, CandidateMismatch, Rejected };

// This object records a VideoOut flip candidate for one outstanding modified
// submit. It does not prove GPU tail ordering, grant a terminal completion
// proof, or release any GNM lease. Native event polling belongs on a worker;
// beginSubmit uses a try-lock so the GNM callback can pass through on contention.
class NativeFlipEventCompletion {
public:
    NativeFlipEventCompletion() = default;
    NativeFlipEventCompletion(const NativeFlipEventCompletion&) = delete;
    NativeFlipEventCompletion& operator=(const NativeFlipEventCompletion&) = delete;
    ~NativeFlipEventCompletion();

    bool arm(std::uint32_t handle, std::uint64_t registrationGeneration, NativeFlipStatus initialStatus, NativeFlipEventOps ops);
    // Call only before any modified submit, with the production dispatch lock held.
    bool resetUnsubmitted();
    bool readyForSubmit() const;
    bool beginSubmit(const GnmCompletionIdentity& identity, std::uint64_t submittedNs);
    bool noteAccepted(const GnmCompletionIdentity& identity);
    bool noteRejected(const GnmCompletionIdentity& identity);
    NativeFlipPollResult poll(std::uint64_t observedNs);
    NativeFlipPollFault lastPollFault() const;
    std::optional<NativeFlipCompletionCandidate> takeCompletion(const GnmCompletionIdentity& identity);
    std::optional<NativeFlipStatus> latestStatus() const;
    std::optional<NativeConsumedFlipEvent> latestConsumedEvent() const;
    void invalidate();

private:
    enum class State : std::uint8_t { Empty, Ready, Attempting, Pending, Completed, Ambiguous };
    bool samePending(const GnmCompletionIdentity& identity) const;

    mutable std::mutex mutex_;
    NativeFlipEventOps ops_{};
    std::uint64_t queue_{};
    std::uint32_t handle_{};
    std::uint64_t registrationGeneration_{};
    NativeFlipStatus latest_{};
    NativeConsumedFlipEvent latestConsumed_{};
    std::uint64_t eventSerial_{};
    GnmCompletionIdentity pending_{};
    std::uint64_t submittedNs_{};
    std::uint64_t submitBaselineSerial_{};
    std::optional<NativeFlipCompletionCandidate> completed_{};
    NativeFlipPollFault lastPollFault_{NativeFlipPollFault::None};
    State state_{State::Empty};
};

// OpenOrbis adapter. Its callback implementation is compiled separately from
// the host-mockable state machine and does not install a hook or start a worker.
NativeFlipEventOps makeNativeFlipEventOps();

}
