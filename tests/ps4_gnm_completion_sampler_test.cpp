#include "platform/ps4/display/ingame/GnmCompletionSampler.hpp"
#include "platform/ps4/display/ingame/GnmFramePresenter.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>

using namespace Winshipping::Ps4::Ingame;

namespace {

struct Fixture {
    alignas(16) std::array<std::uint64_t, 2> words{};
    std::array<std::uint64_t, 2> scripted{};
    std::size_t queries{};
    std::size_t reads{};
    std::size_t deniedQuery{};
    std::size_t failedRead{};
};

bool cpuReadable(void* opaque, const void* address, std::size_t bytes) {
    auto& fixture = *static_cast<Fixture*>(opaque);
    ++fixture.queries;
    return address == fixture.words.data() && bytes == sizeof(std::uint64_t) && fixture.queries != fixture.deniedQuery;
}

bool readAcquire64(void* opaque, const std::uint64_t* address, std::uint64_t& output) {
    auto& fixture = *static_cast<Fixture*>(opaque);
    ++fixture.reads;
    if (address != fixture.words.data() || fixture.reads == fixture.failedRead || fixture.reads > fixture.scripted.size()) return false;
    output = fixture.scripted[fixture.reads - 1u];
    return true;
}

GnmCompletionReadOps ops(Fixture& fixture) { return {&fixture, cpuReadable, readAcquire64}; }

GnmPreparedPresent prepared(const GnmSlotTicket& ticket, std::uint64_t gpu) {
    GnmPreparedPresent result{};
    result.ticket = ticket;
    result.resourceAddresses[3] = gpu;
    return result;
}

GnmMemoryView view(Fixture& fixture, std::uint64_t gpu) { return {fixture.words.data(), gpu, 16u, 16u}; }

}

int main() {
    constexpr std::uint64_t FenceGpu = 0x200000u;
    GnmSlotRetirement slots(1u, 9u);
    const GnmSlotResult reserved = slots.reserve(0u);
    assert(reserved);
    const GnmPreparedPresent pending = prepared(reserved.ticket, FenceGpu);
    Fixture fixture{};
    fixture.scripted = {reserved.ticket.completionValue(), reserved.ticket.completionValue()};
    const GnmCompletionSample complete = sampleGnmCompletion(pending, view(fixture, FenceGpu), ops(fixture));
    assert(complete && complete.verifiedLabel == reserved.ticket.completionValue() && fixture.queries == 2u && fixture.reads == 2u);

    fixture = {};
    fixture.scripted = {static_cast<std::uint64_t>(10u) << 32 | reserved.ticket.sequence, static_cast<std::uint64_t>(10u) << 32 | reserved.ticket.sequence};
    const auto oldGeneration = sampleGnmCompletion(pending, view(fixture, FenceGpu), ops(fixture));
    assert(oldGeneration.error == GnmCompletionSampleError::Pending && oldGeneration.verifiedLabel == 0u && !slots.retire(reserved.ticket, oldGeneration.verifiedLabel));

    fixture = {};
    fixture.scripted = {reserved.ticket.sequence, reserved.ticket.sequence};
    const auto lowWordOnly = sampleGnmCompletion(pending, view(fixture, FenceGpu), ops(fixture));
    assert(lowWordOnly.error == GnmCompletionSampleError::Pending && lowWordOnly.verifiedLabel == 0u);

    fixture = {};
    fixture.scripted = {reserved.ticket.completionValue(), 0u};
    const auto torn = sampleGnmCompletion(pending, view(fixture, FenceGpu), ops(fixture));
    assert(torn.error == GnmCompletionSampleError::Unstable && torn.verifiedLabel == 0u);

    fixture = {};
    fixture.scripted = {reserved.ticket.completionValue(), reserved.ticket.completionValue()};
    fixture.failedRead = 2u;
    const auto failedRead = sampleGnmCompletion(pending, view(fixture, FenceGpu), ops(fixture));
    assert(failedRead.error == GnmCompletionSampleError::ReadFailed && failedRead.verifiedLabel == 0u);

    fixture = {};
    fixture.scripted = {reserved.ticket.completionValue(), reserved.ticket.completionValue()};
    fixture.deniedQuery = 2u;
    const auto mapChanged = sampleGnmCompletion(pending, view(fixture, FenceGpu), ops(fixture));
    assert(mapChanged.error == GnmCompletionSampleError::Unreadable && mapChanged.verifiedLabel == 0u && fixture.reads == 2u);

    fixture = {};
    fixture.scripted = {reserved.ticket.completionValue(), reserved.ticket.completionValue()};
    const auto wrongGpu = sampleGnmCompletion(pending, view(fixture, FenceGpu + 16u), ops(fixture));
    assert(wrongGpu.error == GnmCompletionSampleError::InvalidRequest && fixture.queries == 0u && fixture.reads == 0u);
    GnmMemoryView unaligned = view(fixture, FenceGpu);
    unaligned.cpuAddress = static_cast<std::uint8_t*>(unaligned.cpuAddress) + 1u;
    assert(sampleGnmCompletion(pending, unaligned, ops(fixture)).error == GnmCompletionSampleError::InvalidRequest);
    GnmMemoryView shortView = view(fixture, FenceGpu);
    shortView.requestedBytes = 8u;
    assert(sampleGnmCompletion(pending, shortView, ops(fixture)).error == GnmCompletionSampleError::InvalidRequest);
    GnmMemoryView crossing = view(fixture, (1ull << 48) - 8u);
    GnmPreparedPresent crossingPresent = prepared(reserved.ticket, crossing.gpuAddress);
    assert(sampleGnmCompletion(crossingPresent, crossing, ops(fixture)).error == GnmCompletionSampleError::InvalidRequest);
    GnmPreparedPresent invalidTicket = pending;
    invalidTicket.ticket.generation = 0u;
    assert(sampleGnmCompletion(invalidTicket, view(fixture, FenceGpu), ops(fixture)).error == GnmCompletionSampleError::InvalidRequest);
    assert(sampleGnmCompletion(pending, view(fixture, FenceGpu), {}).error == GnmCompletionSampleError::InvalidRequest);

    assert(slots.retire(reserved.ticket, complete.verifiedLabel) && slots.allRetired());
}
