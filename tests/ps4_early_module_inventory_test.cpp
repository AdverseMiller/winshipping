#include "platform/ps4/game/EarlyModuleInventory.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace Winshipping::Ps4::Game;

namespace {

struct Fixture {
    std::uint32_t lists{};
    std::uint32_t infos{};
    bool failList{};

    static std::int32_t list(void* raw, std::uint32_t* output, std::size_t capacity, std::size_t& reported) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.lists;
        if (self.failList) { reported = 0u; return -7; }
        assert(capacity == EarlyModuleInventoryCapacity);
        output[0] = 0u;
        output[1] = 7u;
        output[2] = 42u;
        reported = 3u;
        return 0;
    }

    static std::int32_t info(void* raw, std::uint32_t handle, EarlyModuleEntry& output) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.infos;
        if (handle == 42u) return -3;
        const char* name = handle == 0u ? "eboot.bin" : "libSceVideoOut.sprx";
        std::memcpy(output.name.data(), name, std::strlen(name) + 1u);
        output.segmentCount = 1u;
        output.segments[0] = {handle == 0u ? 0x400000u : 0x800454000u, 0x1000u, 5};
        output.fingerprint[0] = static_cast<std::uint8_t>(handle + 1u);
        return 0;
    }

    EarlyModuleInventoryOps ops() { return {this, list, info}; }
};

}

int main() {
    static_assert(sizeof(EarlyModuleSegment) == 16u);
    static_assert(sizeof(EarlyModuleEntry) == 352u);
    static_assert(offsetof(EarlyModuleInventory, entries) == 16u);
    static_assert(offsetof(EarlyModuleEntry, segments) == 288u);
    EarlyModuleInventory snapshot{};
    Fixture fixture{};
    assert(captureEarlyModuleInventory(snapshot, fixture.ops()));
    assert(snapshot.phase.load(std::memory_order_acquire) == 2u && snapshot.listResult == 0 && snapshot.reportedCount == 3u && snapshot.capturedCount == 3u);
    assert(fixture.lists == 1u && fixture.infos == 3u);
    assert(snapshot.entries[0].handle == 0u && snapshot.entries[0].infoResult == 0 && std::strcmp(snapshot.entries[0].name.data(), "eboot.bin") == 0);
    assert(snapshot.entries[1].handle == 7u && snapshot.entries[1].infoResult == 0 && std::strcmp(snapshot.entries[1].name.data(), "libSceVideoOut.sprx") == 0);
    assert(snapshot.entries[1].segments[0].begin == 0x800454000u && snapshot.entries[1].segments[0].protection == 5 && snapshot.entries[1].fingerprint[0] == 8u);
    assert(snapshot.entries[2].handle == 42u && snapshot.entries[2].infoResult == -3);
    assert(!captureEarlyModuleInventory(snapshot, fixture.ops()) && fixture.lists == 1u && fixture.infos == 3u);
    EarlyModuleInventory failure{};
    Fixture failed{};
    failed.failList = true;
    assert(!captureEarlyModuleInventory(failure, failed.ops()));
    assert(failure.phase.load(std::memory_order_acquire) == 2u && failure.listResult == -7 && failure.capturedCount == 0u && failed.infos == 0u);
}
