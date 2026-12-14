#include "platform/ps4/display/ingame/NativePassiveGnmCallback.hpp"
#include "platform/ps4/display/ingame/NativeGnmSubmitReads.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

using namespace Winshipping::Ps4::Ingame;

struct Fixture {
    std::array<std::uint32_t, 80> command{};
    std::array<void*, 1> pointers{};
    std::array<std::uint32_t, 1> sizes{320u};
    std::uint32_t originalCalls{};
    std::uint32_t protectedReads{};
    std::uint32_t mappingChecks{};
    bool denyMapping{};

    Fixture() {
        pointers[0] = command.data();
        command[16] = 0x68750777u;
    }
};

Fixture* fixture{};
bool allowInspection{};
std::uint32_t inspectionCalls{};
std::uint32_t expectedCount{1u};
constexpr std::uint64_t FlipArg = 0xF000000000000042ull;

std::int32_t fakeOriginal(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg) {
    assert(fixture);
    assert(count == expectedCount && direct == fixture->pointers.data() && directBytes == fixture->sizes.data());
    assert(compute == nullptr && computeBytes == nullptr);
    assert(handle == 7u && index == 1u && flipMode == 2u && flipArg == FlipArg);
    ++fixture->originalCalls;
    fixture->command[16] = 0x68750781u;
    return 37;
}

bool protectedRead(void*, const void* source, void* destination, std::size_t bytes) {
    assert(fixture);
    ++fixture->protectedReads;
    const auto begin = reinterpret_cast<std::uintptr_t>(fixture->command.data());
    const auto end = begin + sizeof(fixture->command);
    const auto address = reinterpret_cast<std::uintptr_t>(source);
    if ((source == fixture->pointers.data() && bytes == sizeof(fixture->pointers)) || (source == fixture->sizes.data() && bytes == sizeof(fixture->sizes))) {
        std::memcpy(destination, source, bytes);
        return true;
    }
    if (begin <= address && address < end && bytes <= end - address) {
        std::memcpy(destination, source, bytes);
        return true;
    }
    return false;
}

bool readable(void*, const void* source, std::size_t bytes) {
    assert(fixture);
    ++fixture->mappingChecks;
    const auto begin = reinterpret_cast<std::uintptr_t>(fixture->command.data());
    const auto end = begin + sizeof(fixture->command);
    const auto address = reinterpret_cast<std::uintptr_t>(source);
    return !fixture->denyMapping && begin <= address && address < end && bytes <= end - address;
}

std::int32_t submit(Fixture& current, std::uint32_t count = 1u) {
    fixture = &current;
    expectedCount = count;
    return winshipping_ps4_passive_gnm_submit(count, current.pointers.data(), current.sizes.data(), nullptr, nullptr, 7u, 1u, 2u, FlipArg);
}

}

namespace Winshipping::Ps4::Ingame {

bool inspectNativeGnmSubmitAndFlipImport(decltype(&sceGnmSubmitAndFlipCommandBuffers) callback, PassiveImportSnapshot& output) {
    ++inspectionCalls;
    assert(callback == &winshipping_ps4_passive_gnm_submit);
    if (!allowInspection) return false;
    output.originalTarget = reinterpret_cast<std::uint64_t>(&fakeOriginal);
    output.callbackAddress = reinterpret_cast<std::uint64_t>(callback);
    return true;
}

GnmSubmitReadOps makeNativeGnmSubmitReadOps() { return {nullptr, protectedRead, readable}; }

}

int main() {
    PassiveImportSnapshot snapshot{};
    PassiveGnmObservation observation{};
    Fixture first;
    assert(!requestNativePassiveGnmCapture());
    assert(!takeNativePassiveGnmCapture(observation));
    assert(!prepareNativePassiveGnmCallback(snapshot) && inspectionCalls == 1u && !snapshot.originalTarget);
    assert(submit(first) == -1 && first.originalCalls == 0u);

    allowInspection = true;
    assert(prepareNativePassiveGnmCallback(snapshot));
    assert(snapshot.originalTarget == reinterpret_cast<std::uint64_t>(&fakeOriginal));
    assert(!prepareNativePassiveGnmCallback(snapshot) && inspectionCalls == 2u);
    assert(submit(first) == 37 && first.originalCalls == 1u && first.protectedReads == 0u && first.mappingChecks == 0u);

    Fixture captured;
    assert(requestNativePassiveGnmCapture());
    assert(!requestNativePassiveGnmCapture());
    assert(submit(captured) == 37 && captured.originalCalls == 1u && captured.protectedReads > 0u && captured.mappingChecks == 2u);
    assert(!requestNativePassiveGnmCapture());
    assert(takeNativePassiveGnmCapture(observation));
    assert(observation.originalResult == 37 && observation.status == PassiveGnmStatus::Captured);
    assert(observation.count == 1u && observation.handle == 7u && observation.index == 1u && observation.flipMode == 2u);
    std::uint64_t observedFlipArg{};
    std::memcpy(&observedFlipArg, &observation.flipArg, sizeof(observedFlipArg));
    assert(observedFlipArg == FlipArg);
    assert(observation.before[0] == 0x68750777u && observation.after[0] == 0x68750781u);
    assert(!takeNativePassiveGnmCapture(observation));

    Fixture invalid;
    assert(requestNativePassiveGnmCapture());
    assert(submit(invalid, 0u) == 37 && invalid.originalCalls == 1u);
    assert(takeNativePassiveGnmCapture(observation) && observation.status == PassiveGnmStatus::InvalidArguments);

    Fixture unmapped;
    unmapped.denyMapping = true;
    assert(requestNativePassiveGnmCapture());
    assert(submit(unmapped) == 37 && unmapped.originalCalls == 1u);
    assert(takeNativePassiveGnmCapture(observation) && observation.status == PassiveGnmStatus::UnreadableTail);

    Fixture later;
    assert(submit(later) == 37 && later.originalCalls == 1u && later.protectedReads == 0u);
    return 0;
}
