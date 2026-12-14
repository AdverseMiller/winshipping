#include "platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <limits>
#include <thread>

using namespace Winshipping::Ps4::Ingame;

namespace {

constexpr std::uint64_t FirstAddress = 0x20c0000000ull;
constexpr std::uint64_t SurfaceBytes = 0x800000ull;

VideoOutRegistrationObservation registration(std::int32_t handle, std::int32_t startIndex, std::int32_t count) {
    VideoOutRegistrationObservation result{};
    result.handle = handle;
    result.startIndex = startIndex;
    result.count = count;
    result.attributes = {static_cast<std::int32_t>(SdrTenBitVideoOutFormat), 0, 0, 1920u, 1080u, 1920u, {0u, 0u}};
    result.gpuMode = GpuMode::Base;
    for (std::int32_t index = 0; index < count; ++index) result.buffers[static_cast<std::size_t>(index)] = {FirstAddress + static_cast<std::uint64_t>(handle) * 0x10000000ull + static_cast<std::uint64_t>(startIndex + index) * 0x1000000ull, SurfaceBytes};
    return result;
}

}

int main() {
    VideoOutRegistrationTracker tracker;
    const auto first = registration(3, 0, 3);
    RegisteredSurface surface{};
    assert(!tracker.trySnapshot(3u, 1u, surface));
    auto failedCall = first;
    failedCall.result = -1;
    assert(!tracker.observeRegister(failedCall));
    assert(!tracker.trySnapshot(3u, 1u, surface));
    assert(tracker.observeRegister(first));
    assert(tracker.trySnapshot(3u, 1u, surface));
    assert(surface.address == first.buffers[1].address && surface.allocationBytes == SurfaceBytes && surface.handle == 3u && surface.index == 1u && surface.generation != 0u && surface.registeredMask == 0b111u && surface.bufferCount == 3u && surface.registrationGroup == 0);
    assert(surface.width == 1920u && surface.height == 1080u && surface.pixelPitch == 1920u && surface.pixelFormat == SdrTenBitVideoOutFormat && surface.tilingMode == 0u && surface.gpuMode == GpuMode::Base);
    assert(tracker.stillCurrent(surface));
    RegisteredSurface untouched{0xABCDEFu};
    assert(!tracker.observeRegister(failedCall));
    assert(!tracker.stillCurrent(surface) && !tracker.trySnapshot(3u, 1u, untouched));
    assert(tracker.observeRegister(first));
    assert(tracker.trySnapshot(3u, 1u, surface));
    assert(!tracker.trySnapshot(3u, 5u, untouched) && untouched.address == 0xABCDEFu);
    assert(!tracker.trySnapshot(3u, 32u, untouched) && untouched.address == 0xABCDEFu);
    assert(!tracker.trySnapshot(3u, std::numeric_limits<std::uint32_t>::max(), untouched) && untouched.address == 0xABCDEFu);
    assert(!tracker.trySnapshot(4u, 1u, untouched) && untouched.address == 0xABCDEFu);
    tracker.observeUnregister(-1, 3, 1);
    assert(!tracker.stillCurrent(surface));
    assert(tracker.observeRegister(first));
    assert(tracker.trySnapshot(3u, 1u, surface));
    tracker.observeUnregister(0, 3, 1);
    assert(!tracker.stillCurrent(surface));
    assert(tracker.observeRegister(first));
    assert(tracker.trySnapshot(3u, 1u, surface));
    tracker.observeUnregister(0, 3, 0);
    assert(!tracker.stillCurrent(surface) && !tracker.trySnapshot(3u, 1u, untouched));
    assert(tracker.observeRegister(first));
    RegisteredSurface replacement{};
    assert(tracker.trySnapshot(3u, 1u, replacement) && replacement.generation > surface.generation);
    tracker.observeClose(-1, 3);
    assert(!tracker.stillCurrent(replacement));
    assert(tracker.observeRegister(first));
    assert(tracker.trySnapshot(3u, 1u, replacement));
    tracker.observeClose(0, 3);
    assert(!tracker.stillCurrent(replacement));

    auto undersized = first;
    undersized.buffers[0].allocationBytes = 1920ull * 1088u * 4u - 1u;
    assert(!tracker.observeRegister(undersized));
    assert(!tracker.trySnapshot(3u, 1u, untouched));
    auto overlapping = first;
    overlapping.buffers[1].address = overlapping.buffers[0].address + 0x1000u;
    assert(!tracker.observeRegister(overlapping));
    auto unsupported = first;
    unsupported.attributes.pixelFormat = static_cast<std::int32_t>(0x88740000u);
    assert(!tracker.observeRegister(unsupported));
    auto wrongPitch = first;
    wrongPitch.attributes.pixelPitch = 1919u;
    assert(!tracker.observeRegister(wrongPitch));
    auto unknownMode = first;
    unknownMode.gpuMode = GpuMode::Unknown;
    assert(!tracker.observeRegister(unknownMode));
    auto unaligned = first;
    unaligned.buffers[2].address += 1u;
    assert(!tracker.observeRegister(unaligned));
    assert(!tracker.trySnapshot(3u, 1u, untouched));

    assert(tracker.observeRegister(registration(3, 0, 2)));
    RegisteredSurface two{};
    assert(tracker.trySnapshot(3u, 1u, two) && two.registeredMask == 0b11u && two.bufferCount == 2u && two.registrationGroup == 0);
    auto secondGroup = registration(3, 3, 2);
    secondGroup.result = 1;
    assert(tracker.observeRegister(secondGroup));
    RegisteredSurface four{};
    assert(tracker.trySnapshot(3u, 3u, four) && four.registeredMask == 0b11000u && four.bufferCount == 5u && four.registrationGroup == 1 && four.generation > two.generation);
    assert(tracker.stillCurrent(two));
    tracker.observeUnregister(0, 3, 0);
    assert(!tracker.stillCurrent(two) && tracker.stillCurrent(four));
    tracker.observeUnregister(0, 3, 1);
    assert(!tracker.stillCurrent(four));

    VideoOutRegistrationTracker selectiveFailure;
    assert(selectiveFailure.observeRegister(registration(5, 0, 2)));
    auto secondFailureGroup = registration(5, 3, 2);
    secondFailureGroup.result = 1;
    assert(selectiveFailure.observeRegister(secondFailureGroup));
    RegisteredSurface retainedGroup{};
    assert(selectiveFailure.trySnapshot(5u, 3u, retainedGroup));
    selectiveFailure.observeUnregister(-1, 5, 0);
    assert(!selectiveFailure.trySnapshot(5u, 1u, untouched) && selectiveFailure.stillCurrent(retainedGroup));
    selectiveFailure.observeUnregister(-1, 5, 99);
    assert(!selectiveFailure.stillCurrent(retainedGroup));
    assert(selectiveFailure.observeRegister(registration(5, 0, 2)));
    selectiveFailure.observeUnregister(-1, 0, -1);
    assert(!selectiveFailure.trySnapshot(5u, 1u, untouched));

    assert(tracker.observeRegister(registration(3, 0, 2)));
    auto conflictingGroup = registration(3, 1, 2);
    conflictingGroup.result = 2;
    assert(!tracker.observeRegister(conflictingGroup));
    assert(!tracker.trySnapshot(3u, 1u, untouched));
    assert(tracker.observeRegister(registration(4, 0, 2)));
    RegisteredSurface other{};
    assert(tracker.trySnapshot(4u, 0u, other) && other.handle == 4u);
    auto malformedSuccess = registration(4, 0, 2);
    malformedSuccess.count = 9;
    assert(!tracker.observeRegister(malformedSuccess));
    assert(!tracker.stillCurrent(other));

    VideoOutRegistrationTracker full;
    for (std::int32_t handle = 8; handle < 12; ++handle) assert(full.observeRegister(registration(handle, 0, 2)));
    RegisteredSurface fullSurface{};
    assert(full.trySnapshot(8u, 1u, fullSurface));
    auto excessGroup = registration(8, 2, 2);
    excessGroup.result = 1;
    assert(!full.observeRegister(excessGroup));
    assert(!full.stillCurrent(fullSurface) && !full.trySnapshot(8u, 1u, untouched));
    assert(full.trySnapshot(9u, 1u, fullSurface));

    VideoOutRegistrationTracker sequenced;
    const std::uint32_t staleEpoch = sequenced.beginRegister(7);
    assert(staleEpoch != 0u && !sequenced.trySnapshot(7u, 1u, untouched));
    sequenced.observeClose(0, 7);
    assert(!sequenced.observeRegisterIfCurrent(staleEpoch, registration(7, 0, 2)) && !sequenced.trySnapshot(7u, 1u, untouched));
    const std::uint32_t currentEpoch = sequenced.beginRegister(7);
    assert(currentEpoch > staleEpoch && sequenced.observeRegisterIfCurrent(currentEpoch, registration(7, 0, 2)));
    RegisteredSurface current{};
    assert(sequenced.trySnapshot(7u, 1u, current));
    auto staleFailure = registration(7, 0, 2);
    staleFailure.result = -1;
    assert(!sequenced.observeRegisterIfCurrent(staleEpoch, staleFailure) && sequenced.stillCurrent(current));
    const std::uint32_t olderRegister = sequenced.beginRegister(7);
    const std::uint32_t newerRegister = sequenced.beginRegister(7);
    assert(olderRegister != 0u && newerRegister > olderRegister);
    assert(sequenced.observeRegisterIfCurrent(newerRegister, registration(7, 0, 2)));
    assert(sequenced.trySnapshot(7u, 1u, current));
    assert(!sequenced.observeRegisterIfCurrent(olderRegister, registration(7, 0, 2)) && sequenced.stillCurrent(current));
    assert(sequenced.beginRegister(0) != 0u && !sequenced.trySnapshot(7u, 1u, untouched));

    VideoOutRegistrationTracker concurrent;
    std::atomic<bool> writerDone{false};
    std::thread writer([&]() {
        const auto observation = registration(7, 0, 2);
        for (unsigned index = 0; index < 2000u; ++index) {
            assert(concurrent.observeRegister(observation));
            concurrent.observeUnregister(0, 7, 0);
        }
        writerDone.store(true, std::memory_order_release);
    });
    while (!writerDone.load(std::memory_order_acquire)) {
        RegisteredSurface sampled{};
        if (!concurrent.trySnapshot(7u, 1u, sampled)) continue;
        assert(sampled.address != 0u && sampled.generation != 0u && sampled.registeredMask == 0b11u && sampled.bufferCount == 2u);
    }
    writer.join();
    assert(!concurrent.trySnapshot(7u, 1u, untouched));

    VideoOutRegistrationTracker guarded;
    auto lease = guarded.tryLockSubmission();
    assert(lease.owns_lock() && guarded.mutationAllowed(lease));
    auto nested = guarded.tryLockMutation();
    assert(nested.owns_lock());
    assert(guarded.beginModifiedSubmit(lease) && !guarded.beginModifiedSubmit(nested));
    assert(!guarded.mutationAllowed(lease) && !guarded.mutationAllowed(nested));
    guarded.endModifiedSubmit(lease);
    assert(guarded.mutationAllowed(lease) && guarded.mutationAllowed(nested));
    auto foreign = tracker.tryLockSubmission();
    assert(foreign.owns_lock() && !guarded.beginModifiedSubmit(foreign) && !guarded.mutationAllowed(foreign));
}
