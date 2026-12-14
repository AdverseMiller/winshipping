#include "platform/ps4/display/ingame/PassiveGnmObserver.hpp"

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
    unsigned originalCalls{};
    unsigned tailReads{};
    bool mutatePointer{};
    bool mutateFinalTailRead{};
    bool rejectTailMap{};

    Fixture() {
        pointers[0] = command.data();
        command[16] = 0x68750777u;
    }

    static bool read(void* context, const void* source, void* destination, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(context);
        const auto address = reinterpret_cast<std::uintptr_t>(source);
        const auto commands = reinterpret_cast<std::uintptr_t>(fixture.command.data());
        const auto pointers = reinterpret_cast<std::uintptr_t>(fixture.pointers.data());
        const auto sizes = reinterpret_cast<std::uintptr_t>(fixture.sizes.data());
        if (address == pointers && bytes == sizeof(fixture.pointers)) { std::memcpy(destination, source, bytes); return true; }
        if (address == sizes && bytes == sizeof(fixture.sizes)) { std::memcpy(destination, source, bytes); return true; }
        if (address >= commands && address < commands + sizeof(fixture.command) && bytes <= commands + sizeof(fixture.command) - address) {
            std::memcpy(destination, source, bytes);
            if (bytes == PassiveGnmTailWords * sizeof(std::uint32_t) && ++fixture.tailReads == 4 && fixture.mutateFinalTailRead) static_cast<std::uint32_t*>(destination)[0] ^= 1u;
            return true;
        }
        return false;
    }

    static bool readable(void* context, const void* source, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(context);
        if (fixture.rejectTailMap) return false;
        const auto address = reinterpret_cast<std::uintptr_t>(source);
        const auto commands = reinterpret_cast<std::uintptr_t>(fixture.command.data());
        return address >= commands && address < commands + sizeof(fixture.command) && bytes <= commands + sizeof(fixture.command) - address;
    }

    static std::int32_t original(void* context, const GnmSubmitCall& call) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.originalCalls;
        assert(call.direct == fixture.pointers.data() && call.directBytes == fixture.sizes.data() && call.handle == 7u && call.index == 1u && call.flipMode == 2u && call.flipArg == 42);
        fixture.command[16] = 0x68750781u;
        if (fixture.mutatePointer) fixture.pointers[0] = reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(fixture.command.data()) + 4u);
        return 0;
    }

    GnmSubmitCall call() { return {1u, pointers.data(), sizes.data(), nullptr, nullptr, 7u, 1u, 2u, 42}; }
    GnmSubmitOriginal originalOps() { return {this, original}; }
    GnmSubmitReadOps readOps() { return {this, read, readable}; }
};

}

int main() {
    Fixture valid;
    const auto captured = observePassiveGnmSubmit(valid.call(), valid.originalOps(), valid.readOps(), true);
    assert(valid.originalCalls == 1u && captured.originalResult == 0 && captured.status == PassiveGnmStatus::Captured);
    assert(captured.count == 1u && captured.handle == 7u && captured.index == 1u && captured.flipMode == 2u && captured.flipArg == 42);
    assert(captured.finalDirectAddress == reinterpret_cast<std::uintptr_t>(valid.command.data()) && captured.finalDirectBytes == 320u && captured.before[0] == 0x68750777u && captured.after[0] == 0x68750781u);

    Fixture skipped;
    const auto notRequested = observePassiveGnmSubmit(skipped.call(), skipped.originalOps(), skipped.readOps(), false);
    assert(skipped.originalCalls == 1u && skipped.tailReads == 0u && notRequested.status == PassiveGnmStatus::NotRequested);

    Fixture invalid;
    auto invalidCall = invalid.call();
    invalidCall.count = MaximumIntegratedBuffers + 1u;
    const auto invalidResult = observePassiveGnmSubmit(invalidCall, invalid.originalOps(), invalid.readOps(), true);
    assert(invalid.originalCalls == 1u && invalidResult.status == PassiveGnmStatus::InvalidArguments);

    Fixture changed;
    changed.mutatePointer = true;
    const auto changedResult = observePassiveGnmSubmit(changed.call(), changed.originalOps(), changed.readOps(), true);
    assert(changed.originalCalls == 1u && changedResult.status == PassiveGnmStatus::ArgumentsChanged);

    Fixture unreadable;
    unreadable.rejectTailMap = true;
    const auto unreadableResult = observePassiveGnmSubmit(unreadable.call(), unreadable.originalOps(), unreadable.readOps(), true);
    assert(unreadable.originalCalls == 1u && unreadableResult.status == PassiveGnmStatus::UnreadableTail);

    Fixture torn;
    torn.mutateFinalTailRead = true;
    const auto tornResult = observePassiveGnmSubmit(torn.call(), torn.originalOps(), torn.readOps(), true);
    assert(torn.originalCalls == 1u && tornResult.status == PassiveGnmStatus::TailChanged);

    Fixture missing;
    const auto noOriginal = observePassiveGnmSubmit(missing.call(), {}, missing.readOps(), true);
    assert(missing.originalCalls == 0u && noOriginal.status == PassiveGnmStatus::MissingOriginal);
}
