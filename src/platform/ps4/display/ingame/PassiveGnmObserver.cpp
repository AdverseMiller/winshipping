#include "platform/ps4/display/ingame/PassiveGnmObserver.hpp"

#include <array>
#include <cstring>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumUserAddress = 1ull << 48;
constexpr std::size_t TailBytes = PassiveGnmTailWords * sizeof(std::uint32_t);

bool validRange(const void* source, std::size_t bytes) {
    const auto address = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(source));
    return address >= 0x10000u && address < MaximumUserAddress && bytes && bytes <= MaximumUserAddress - address;
}

bool copy(const GnmSubmitReadOps& reads, const void* source, void* destination, std::size_t bytes) { return reads.read && destination && validRange(source, bytes) && reads.read(reads.context, source, destination, bytes); }

bool sameArguments(const std::array<void*, MaximumIntegratedBuffers>& firstPointers, const std::array<void*, MaximumIntegratedBuffers>& secondPointers, const std::array<std::uint32_t, MaximumIntegratedBuffers>& firstSizes, const std::array<std::uint32_t, MaximumIntegratedBuffers>& secondSizes, std::uint32_t count) { return std::memcmp(firstPointers.data(), secondPointers.data(), count * sizeof(void*)) == 0 && std::memcmp(firstSizes.data(), secondSizes.data(), count * sizeof(std::uint32_t)) == 0; }

PassiveGnmStatus captureBefore(const GnmSubmitCall& call, GnmSubmitReadOps reads, PassiveGnmObservation& observation, std::array<void*, MaximumIntegratedBuffers>& pointers, std::array<std::uint32_t, MaximumIntegratedBuffers>& sizes, const void*& tail) {
    if (!reads.read || !reads.readable || !call.count || call.count > MaximumIntegratedBuffers || !validRange(call.direct, call.count * sizeof(void*)) || !validRange(call.directBytes, call.count * sizeof(std::uint32_t))) return PassiveGnmStatus::InvalidArguments;
    std::array<void*, MaximumIntegratedBuffers> confirmationPointers{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> confirmationSizes{};
    if (!copy(reads, call.direct, pointers.data(), call.count * sizeof(void*)) || !copy(reads, call.directBytes, sizes.data(), call.count * sizeof(std::uint32_t)) || !copy(reads, call.direct, confirmationPointers.data(), call.count * sizeof(void*)) || !copy(reads, call.directBytes, confirmationSizes.data(), call.count * sizeof(std::uint32_t))) return PassiveGnmStatus::UnreadableArguments;
    if (!sameArguments(pointers, confirmationPointers, sizes, confirmationSizes, call.count)) return PassiveGnmStatus::ArgumentsChanged;
    const std::uint32_t finalBytes = sizes[call.count - 1u];
    const auto finalAddress = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(pointers[call.count - 1u]));
    if (finalBytes < TailBytes || finalBytes > MaximumIntegratedCommandBytes || (finalBytes & 3u) || (finalAddress & 3u) || !validRange(pointers[call.count - 1u], finalBytes)) return PassiveGnmStatus::InvalidArguments;
    tail = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(finalAddress + finalBytes - TailBytes));
    if (!reads.readable(reads.context, tail, TailBytes)) return PassiveGnmStatus::UnreadableTail;
    std::array<std::uint32_t, PassiveGnmTailWords> confirmationTail{};
    if (!copy(reads, tail, observation.before.data(), TailBytes) || !copy(reads, tail, confirmationTail.data(), TailBytes)) return PassiveGnmStatus::UnreadableTail;
    if (observation.before != confirmationTail) return PassiveGnmStatus::TailChanged;
    observation.finalDirectAddress = finalAddress;
    observation.finalDirectBytes = finalBytes;
    return PassiveGnmStatus::Captured;
}

}

PassiveGnmObservation observePassiveGnmSubmit(const GnmSubmitCall& call, GnmSubmitOriginal original, GnmSubmitReadOps reads, bool capture) {
    PassiveGnmObservation observation{};
    observation.count = call.count;
    observation.handle = call.handle;
    observation.index = call.index;
    observation.flipMode = call.flipMode;
    observation.flipArg = call.flipArg;
    if (!original.call) return observation;
    if (!capture) {
        observation.originalResult = original.call(original.context, call);
        observation.status = PassiveGnmStatus::NotRequested;
        return observation;
    }
    std::array<void*, MaximumIntegratedBuffers> pointers{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> sizes{};
    const void* tail{};
    const PassiveGnmStatus before = captureBefore(call, reads, observation, pointers, sizes, tail);
    observation.originalResult = original.call(original.context, call);
    if (before != PassiveGnmStatus::Captured) { observation.status = before; return observation; }
    std::array<void*, MaximumIntegratedBuffers> confirmationPointers{};
    std::array<std::uint32_t, MaximumIntegratedBuffers> confirmationSizes{};
    if (!copy(reads, call.direct, confirmationPointers.data(), call.count * sizeof(void*)) || !copy(reads, call.directBytes, confirmationSizes.data(), call.count * sizeof(std::uint32_t))) { observation.status = PassiveGnmStatus::UnreadableArguments; return observation; }
    if (!sameArguments(pointers, confirmationPointers, sizes, confirmationSizes, call.count)) { observation.status = PassiveGnmStatus::ArgumentsChanged; return observation; }
    if (!reads.readable(reads.context, tail, TailBytes)) { observation.status = PassiveGnmStatus::UnreadableTail; return observation; }
    std::array<std::uint32_t, PassiveGnmTailWords> confirmationTail{};
    if (!copy(reads, tail, observation.after.data(), TailBytes) || !copy(reads, tail, confirmationTail.data(), TailBytes)) { observation.status = PassiveGnmStatus::UnreadableTail; return observation; }
    observation.status = observation.after == confirmationTail ? PassiveGnmStatus::Captured : PassiveGnmStatus::TailChanged;
    return observation;
}

}
