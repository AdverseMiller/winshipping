#include "platform/ps4/display/ingame/NativeFlipEventCompletion.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

namespace {

using namespace Winshipping::Ps4::Ingame;

struct FakeVideoOut {
    NativeFlipStatus status{};
    NativeFlipEventSample nextEvent{NativeFlipEventSample::None};
    std::int64_t nextArg{};
    bool allowAdd{true};
    unsigned creates{};
    unsigned adds{};
    unsigned deletes{};
    unsigned polls{};
    unsigned statusReads{};
};

bool createQueue(void* raw, std::uint64_t& output) {
    auto& fake = *static_cast<FakeVideoOut*>(raw);
    ++fake.creates;
    output = 0x1234u;
    return true;
}

bool addFlipEvent(void* raw, std::uint64_t, std::uint32_t) {
    auto& fake = *static_cast<FakeVideoOut*>(raw);
    ++fake.adds;
    return fake.allowAdd;
}

void deleteFlipEvent(void* raw, std::uint64_t, std::uint32_t) { ++static_cast<FakeVideoOut*>(raw)->deletes; }
void deleteQueue(void* raw, std::uint64_t) { ++static_cast<FakeVideoOut*>(raw)->deletes; }

NativeFlipEventSample pollEvent(void* raw, std::uint64_t, NativeFlipEventRecord& output) {
    auto& fake = *static_cast<FakeVideoOut*>(raw);
    ++fake.polls;
    const auto result = fake.nextEvent;
    output.flipArg = fake.nextArg;
    fake.nextEvent = NativeFlipEventSample::None;
    return result;
}

bool readStatus(void* raw, std::uint32_t, NativeFlipStatus& output) {
    auto& fake = *static_cast<FakeVideoOut*>(raw);
    ++fake.statusReads;
    output = fake.status;
    return true;
}

NativeFlipEventOps ops(FakeVideoOut& fake) { return {&fake, createQueue, addFlipEvent, deleteFlipEvent, deleteQueue, pollEvent, readStatus}; }

GnmCompletionIdentity identity(std::uint64_t flipArg, std::uint32_t generation = 7u) {
    GnmCompletionIdentity result{};
    result.ticket = {0u, static_cast<std::uint32_t>(flipArg), 1u};
    result.surface.handle = 5u;
    result.surface.index = 1u;
    result.surface.generation = generation;
    result.frameSequence = flipArg;
    result.flipArg = flipArg;
    return result;
}

void successfulCandidate() {
    FakeVideoOut fake{{10u, 100, 0, 0, 0}};
    {
        NativeFlipEventCompletion completion;
        assert(completion.arm(5u, 7u, fake.status, ops(fake)));
        assert(completion.readyForSubmit());
        const auto first = identity(101u);
        assert(completion.beginSubmit(first, 1000u));
        fake.nextEvent = NativeFlipEventSample::Signaled;
        fake.nextArg = 101;
        assert(completion.poll(1001u) == NativeFlipPollResult::InFlight && fake.polls == 0u);
        assert(completion.noteAccepted(first));
        fake.status = {11u, 101, 1, 0, 0};
        assert(completion.poll(1010u) == NativeFlipPollResult::Candidate);
        assert(!completion.readyForSubmit());
        assert(!completion.takeCompletion(identity(102u)));
        const auto candidate = completion.takeCompletion(first);
        assert(candidate && candidate->handle == 5u && candidate->registrationGeneration == 7u && candidate->eventSerial == 1u && candidate->flipArg == 101 && candidate->index == 1 && candidate->submittedNs == 1000u && candidate->observedNs == 1010u);
        assert(candidate->statusCurrentBuffer == 1);
        assert(completion.readyForSubmit());
        assert(!completion.beginSubmit(identity(101u), 1100u));
        assert(!completion.beginSubmit(identity(102u, 8u), 1100u));
        const auto second = identity(102u);
        assert(completion.beginSubmit(second, 1100u) && completion.noteAccepted(second));
        fake.status = {12u, 101, 0, 0, 0};
        fake.nextEvent = NativeFlipEventSample::Signaled;
        fake.nextArg = 101;
        assert(completion.poll(1110u) == NativeFlipPollResult::Waiting);
        fake.status = {13u, 102, 1, 0, 0};
        fake.nextEvent = NativeFlipEventSample::Signaled;
        fake.nextArg = 102;
        assert(completion.poll(1120u) == NativeFlipPollResult::Candidate);
        assert(completion.latestConsumedEvent()->serial == 3u);
        assert(completion.takeCompletion(second));
        assert(completion.latestStatus()->flipCount == 13u);
    }
    assert(fake.creates == 1u && fake.adds == 1u && fake.deletes == 2u && fake.statusReads == 3u);
}

void nativeEventIdContract() {
    assert(classifyNativeVideoOutEventId(0) == NativeFlipEventSample::Signaled);
    assert(classifyNativeVideoOutEventId(6) == NativeFlipEventSample::None);
    assert(classifyNativeVideoOutEventId(5) == NativeFlipEventSample::None);
    assert(classifyNativeVideoOutEventId(static_cast<std::int32_t>(0x8029000Du)) == NativeFlipEventSample::Error);
}

void idleEventErrorDoesNotPoison() {
    FakeVideoOut fake{{10u, 100, 0, 0, 0}};
    NativeFlipEventCompletion completion;
    assert(completion.arm(5u, 7u, fake.status, ops(fake)));
    fake.nextEvent = NativeFlipEventSample::Error;
    assert(completion.poll(1000u) == NativeFlipPollResult::NoEvent);
    assert(completion.readyForSubmit());
    const auto pending = identity(101u);
    assert(completion.beginSubmit(pending, 1010u) && completion.noteAccepted(pending));
    fake.nextEvent = NativeFlipEventSample::Error;
    assert(completion.poll(1020u) == NativeFlipPollResult::Ambiguous);
    assert(!completion.readyForSubmit());
}

void idleObserverCanResetBeforeSubmit() {
    FakeVideoOut fake{{10u, 100, 0, 0, 0}};
    NativeFlipEventCompletion completion;
    assert(completion.arm(5u, 7u, fake.status, ops(fake)));
    assert(completion.resetUnsubmitted());
    assert(fake.deletes == 2u && !completion.readyForSubmit());
    assert(completion.arm(5u, 8u, fake.status, ops(fake)));
    const auto pending = identity(101u, 8u);
    assert(completion.beginSubmit(pending, 1000u) && completion.noteAccepted(pending));
    assert(!completion.resetUnsubmitted());
}

void ambiguousPaths() {
    FakeVideoOut fake{{2u, 2, 0, 0, 0}};
    {
        NativeFlipEventCompletion completion;
        assert(completion.arm(5u, 7u, fake.status, ops(fake)));
        const auto pending = identity(3u);
        assert(completion.beginSubmit(pending, 100u) && completion.noteAccepted(pending));
        // Two unrelated flips completed before the worker saw either event.
        fake.status = {4u, 5, 0, 0, 0};
        fake.nextEvent = NativeFlipEventSample::Signaled;
        fake.nextArg = 4;
        assert(completion.poll(110u) == NativeFlipPollResult::Ambiguous);
        assert(!completion.takeCompletion(pending) && !completion.readyForSubmit());
    }
    {
        NativeFlipEventCompletion completion;
        fake.status = {2u, 2, 0, 0, 0};
        assert(completion.arm(5u, 7u, fake.status, ops(fake)));
        assert(!completion.beginSubmit(identity(2u), 100u));
        assert(!completion.beginSubmit(identity(3u, 8u), 100u));
        const auto pending = identity(3u);
        assert(completion.beginSubmit(pending, 100u) && completion.noteAccepted(pending));
        fake.status = {3u, 3, 0, 0, 0};
        fake.nextEvent = NativeFlipEventSample::Signaled;
        fake.nextArg = 3;
        assert(completion.poll(110u) == NativeFlipPollResult::Ambiguous);
        assert(!completion.takeCompletion(pending));
    }
    {
        NativeFlipEventCompletion completion;
        fake.status = {2u, 2, 0, 0, 0};
        assert(completion.arm(5u, 7u, fake.status, ops(fake)));
        const auto pending = identity(3u);
        assert(completion.beginSubmit(pending, 100u) && completion.noteRejected(pending));
        assert(completion.poll(110u) == NativeFlipPollResult::Ambiguous);
    }
}

void exactEventSurvivesStatusAdvance() {
    FakeVideoOut fake{{20u, 20, 0, 0, 0}};
    NativeFlipEventCompletion completion;
    assert(completion.arm(5u, 7u, fake.status, ops(fake)));
    const auto pending = identity(21u);
    assert(completion.beginSubmit(pending, 100u) && completion.noteAccepted(pending));
    // The latest status belongs to another buffer, but this event names the
    // exact pending flip argument and its status count advanced monotonically.
    fake.status = {23u, 23, 0, 0, 0};
    fake.nextEvent = NativeFlipEventSample::Signaled;
    fake.nextArg = 21;
    assert(completion.poll(120u) == NativeFlipPollResult::Candidate);
    const auto candidate = completion.takeCompletion(pending);
    assert(candidate && candidate->flipArg == 21 && candidate->eventSerial == 1u && candidate->index == 1 && candidate->statusCurrentBuffer == 0);
}

void queuedStatusCountMayDecrease() {
    FakeVideoOut fake{{8u, 100, 0, 0, 0}};
    NativeFlipEventCompletion completion;
    assert(completion.arm(5u, 7u, fake.status, ops(fake)));
    const auto pending = identity(101u);
    assert(completion.beginSubmit(pending, 100u) && completion.noteAccepted(pending));
    fake.status = {0u, 101, 1, 0, 0};
    fake.nextEvent = NativeFlipEventSample::Signaled;
    fake.nextArg = 101;
    assert(completion.poll(110u) == NativeFlipPollResult::Candidate);
    assert(completion.takeCompletion(pending)->eventSerial == 1u);
    fake.status = {0u, 102, 0, 0, 0};
    fake.nextEvent = NativeFlipEventSample::Signaled;
    fake.nextArg = 102;
    assert(completion.poll(120u) == NativeFlipPollResult::BaselineUpdated);
    const auto later = completion.latestConsumedEvent();
    assert(later && later->serial == 2u && later->flipArg == 102 && later->handle == 5u && later->registrationGeneration == 7u);
}

void setupFailureCleansQueue() {
    FakeVideoOut fake{{1u, 1, 0, 0, 0}};
    fake.allowAdd = false;
    NativeFlipEventCompletion completion;
    assert(!completion.arm(5u, 7u, fake.status, ops(fake)));
    assert(fake.creates == 1u && fake.adds == 1u && fake.deletes == 1u);
    assert(!completion.readyForSubmit());
}

}

int main() {
    nativeEventIdContract();
    idleEventErrorDoesNotPoison();
    idleObserverCanResetBeforeSubmit();
    successfulCandidate();
    ambiguousPaths();
    exactEventSurvivesStatusAdvance();
    queuedStatusCountMayDecrease();
    setupFailureCleansQueue();
    std::cout << "PS4 native flip event completion candidate tests passed\n";
}
