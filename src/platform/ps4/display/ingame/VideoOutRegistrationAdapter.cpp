#include "platform/ps4/display/ingame/VideoOutRegistrationAdapter.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumUserAddress = 1ull << 48;

bool validSource(const void* source, std::size_t bytes) {
    const auto address = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(source));
    return address >= 0x10000u && address < MaximumUserAddress && bytes && bytes <= MaximumUserAddress - address;
}

bool copySource(VideoOutRegistrationReadOps reads, const void* source, void* output, std::size_t bytes) { return reads.copy && output && validSource(source, bytes) && reads.copy(reads.context, source, output, bytes); }

bool publish(VideoOutRegistrationTracker& tracker, const VideoOutRegistrationObservation& observation, std::uint32_t epoch) { return epoch ? tracker.observeRegisterIfCurrent(epoch, observation) : tracker.observeRegister(observation); }

bool invalidate(VideoOutRegistrationTracker& tracker, std::int32_t handle, std::uint32_t epoch) {
    VideoOutRegistrationObservation failure{};
    failure.result = -1;
    failure.handle = handle;
    return publish(tracker, failure, epoch);
}

}

bool observeVideoOutRegister(VideoOutRegistrationTracker& tracker, const VideoOutRegisterCall& call, VideoOutRegistrationReadOps reads, VideoOutSurfaceProtectionOps protection) {
    if (call.result < 0) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    if (!reads.copy || !protection.query || call.handle <= 0 || call.startIndex < 0 || call.count < 1 || call.startIndex >= static_cast<std::int32_t>(MaximumTrackedVideoOutBuffers) || call.count > static_cast<std::int32_t>(MaximumTrackedVideoOutBuffers) - call.startIndex || (call.gpuMode != GpuMode::Base && call.gpuMode != GpuMode::Neo)) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    const std::size_t pointerBytes = static_cast<std::size_t>(call.count) * sizeof(void*);
    std::array<void*, MaximumTrackedVideoOutBuffers> firstPointers{};
    std::array<void*, MaximumTrackedVideoOutBuffers> secondPointers{};
    VideoOutBufferAttributes firstAttributes{};
    VideoOutBufferAttributes secondAttributes{};
    if (!copySource(reads, call.addresses, firstPointers.data(), pointerBytes) || !copySource(reads, call.attributes, &firstAttributes, sizeof(firstAttributes))) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    if (!copySource(reads, call.addresses, secondPointers.data(), pointerBytes) || !copySource(reads, call.attributes, &secondAttributes, sizeof(secondAttributes))) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    if (std::memcmp(firstPointers.data(), secondPointers.data(), pointerBytes) != 0 || std::memcmp(&firstAttributes, &secondAttributes, sizeof(firstAttributes)) != 0) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    VideoOutRegistrationObservation observation{};
    observation.result = call.result;
    observation.handle = call.handle;
    observation.startIndex = call.startIndex;
    observation.count = call.count;
    observation.attributes = firstAttributes;
    observation.gpuMode = call.gpuMode;
    for (std::int32_t index = 0; index < call.count; ++index) {
        const auto address = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(firstPointers[static_cast<std::size_t>(index)]));
        if (!verifyVideoOutSurface(protection, address, firstAttributes, observation.buffers[static_cast<std::size_t>(index)])) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    }
    if (!copySource(reads, call.addresses, secondPointers.data(), pointerBytes) || !copySource(reads, call.attributes, &secondAttributes, sizeof(secondAttributes))) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    if (std::memcmp(firstPointers.data(), secondPointers.data(), pointerBytes) != 0 || std::memcmp(&firstAttributes, &secondAttributes, sizeof(firstAttributes)) != 0) return invalidate(tracker, call.handle, call.expectedMutationEpoch);
    return publish(tracker, observation, call.expectedMutationEpoch);
}

}
