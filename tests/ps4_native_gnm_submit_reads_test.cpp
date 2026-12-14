#include "platform/ps4/display/ingame/NativeGnmSubmitReads.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

using namespace Winshipping::Ps4::Ingame;

namespace {

constexpr std::uintptr_t MaximumUserAddress = static_cast<std::uintptr_t>(1ull << 48);

struct Region { std::uintptr_t begin{}; std::uintptr_t end{}; std::int32_t protection{}; };

struct Fixture {
    std::vector<Region> regions;
    std::uintptr_t copyBegin{};
    std::uintptr_t copyEnd{};
    std::size_t queries{};
    std::size_t reads{};
    std::size_t failQuery{};
    bool failRead{};
    bool oneByteRegions{};
    bool malformedBegin{};
    bool malformedEnd{};
};

Fixture* current{};

}

extern "C" std::int32_t sceKernelQueryMemoryProtection(void* address, void** begin, void** end, std::int32_t* protection) {
    Fixture& fixture = *current;
    ++fixture.queries;
    if (fixture.queries == fixture.failQuery) return -1;
    const std::uintptr_t cursor = reinterpret_cast<std::uintptr_t>(address);
    if (fixture.oneByteRegions) {
        *begin = reinterpret_cast<void*>(cursor);
        *end = reinterpret_cast<void*>(cursor + 1u);
        *protection = 0x33;
        return 0;
    }
    for (const Region& region : fixture.regions) {
        if (cursor < region.begin || cursor >= region.end) continue;
        *begin = reinterpret_cast<void*>(fixture.malformedBegin ? cursor + 1u : region.begin);
        *end = reinterpret_cast<void*>(fixture.malformedEnd ? cursor : region.end);
        *protection = region.protection;
        return 0;
    }
    return -1;
}

namespace Winshipping::Ps4 {

std::int32_t readCurrentProcessSafely(std::uint64_t address, void* destination, std::size_t length) {
    Fixture& fixture = *current;
    ++fixture.reads;
    if (fixture.failRead || !destination || address < fixture.copyBegin || address > fixture.copyEnd || length > fixture.copyEnd - address) return -1;
    std::memcpy(destination, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)), length);
    return 0;
}

}

int main() {
    std::array<std::uint8_t, 128> backing{};
    for (std::size_t index = 0; index < backing.size(); ++index) backing[index] = static_cast<std::uint8_t>(index);
    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(backing.data());
    assert(base >= 0x10000u && base < MaximumUserAddress && backing.size() < MaximumUserAddress - base);
    Fixture fixture{};
    fixture.copyBegin = base;
    fixture.copyEnd = base + backing.size();
    fixture.regions.push_back({base, base + backing.size(), 0x33});
    current = &fixture;
    const GnmSubmitReadOps ops = makeNativeGnmSubmitReadOps();
    assert(!ops.context && ops.read && ops.readable);

    std::array<std::uint8_t, 48> copied{};
    assert(ops.read(ops.context, backing.data() + 8u, copied.data(), copied.size()));
    assert(fixture.reads == 1u && std::memcmp(copied.data(), backing.data() + 8u, copied.size()) == 0);
    assert(ops.readable(ops.context, backing.data() + 8u, copied.size()) && fixture.queries == 1u);

    fixture.regions = {{base, base + 32u, 0x01}, {base + 32u, base + backing.size(), 0x33}};
    fixture.queries = 0u;
    assert(ops.readable(ops.context, backing.data() + 8u, copied.size()) && fixture.queries == 2u);
    fixture.regions[1].begin = base + 33u;
    fixture.queries = 0u;
    assert(!ops.readable(ops.context, backing.data() + 8u, copied.size()) && fixture.queries == 2u);
    fixture.regions[1].begin = base + 32u;
    fixture.regions[1].protection = 0x30;
    fixture.queries = 0u;
    assert(!ops.readable(ops.context, backing.data() + 8u, copied.size()) && fixture.queries == 2u);

    fixture.regions = {{base, base + backing.size(), 0x33}};
    fixture.queries = 0u;
    fixture.failQuery = 1u;
    assert(!ops.readable(ops.context, backing.data(), 16u) && fixture.queries == 1u);
    fixture.failQuery = 0u;
    fixture.malformedBegin = true;
    assert(!ops.readable(ops.context, backing.data(), 16u));
    fixture.malformedBegin = false;
    fixture.malformedEnd = true;
    assert(!ops.readable(ops.context, backing.data(), 16u));
    fixture.malformedEnd = false;

    fixture.reads = 0u;
    assert(!ops.read(ops.context, backing.data(), nullptr, 8u) && fixture.reads == 0u);
    assert(!ops.read(ops.context, backing.data(), copied.data(), 65537u) && fixture.reads == 0u);
    fixture.failRead = true;
    assert(!ops.read(ops.context, backing.data(), copied.data(), 8u) && fixture.reads == 1u);
    fixture.failRead = false;

    fixture.queries = 0u;
    assert(!ops.readable(ops.context, nullptr, 16u) && fixture.queries == 0u);
    assert(!ops.readable(ops.context, backing.data(), 0u) && fixture.queries == 0u);
    assert(!ops.readable(ops.context, reinterpret_cast<const void*>(MaximumUserAddress - 8u), 16u) && fixture.queries == 0u);
    assert(!ops.readable(ops.context, reinterpret_cast<const void*>(MaximumUserAddress), 16u) && fixture.queries == 0u);
    assert(!ops.readable(ops.context, backing.data(), 0x00400000u) && fixture.queries == 0u);

    fixture.oneByteRegions = true;
    fixture.queries = 0u;
    assert(!ops.readable(ops.context, backing.data(), 4097u) && fixture.queries == 4096u);
}
