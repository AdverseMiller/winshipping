#include "platform/ps4/display/ingame/VideoOutSurfaceVerifier.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>

using namespace Winshipping::Ps4::Ingame;

namespace {

constexpr std::uint64_t Base = 0x20c0000000ull;
constexpr std::uint64_t PageBytes = 0x4000u;
constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;

struct Region {
    std::uint64_t begin{};
    std::uint64_t end{};
    std::int32_t protection{};
};

struct Fixture {
    std::array<Region, 3> regions{};
    std::size_t count{};
    std::size_t calls{};
    std::size_t failOnCall{};
    std::size_t tearOnCall{};
    std::size_t falseBeginOnCall{};
    std::size_t shortEndOnCall{};
};

Fixture* nativeFixture{};

VideoOutBufferAttributes attributes(std::uint32_t width = 16u, std::uint32_t height = 48u, std::uint32_t pitch = 128u) { return {static_cast<std::int32_t>(SdrEightBitVideoOutFormat), 0, 0, width, height, pitch, {0u, 0u}}; }

std::int32_t query(void* context, void* address, void** begin, void** end, std::int32_t* protection) {
    auto& fixture = *static_cast<Fixture*>(context);
    ++fixture.calls;
    if (fixture.calls == fixture.failOnCall) return -1;
    const std::uint64_t requested = reinterpret_cast<std::uintptr_t>(address);
    for (std::size_t index = 0; index < fixture.count; ++index) {
        const Region& region = fixture.regions[index];
        if (requested < region.begin || requested >= region.end) continue;
        *begin = reinterpret_cast<void*>(static_cast<std::uintptr_t>(fixture.calls == fixture.falseBeginOnCall ? requested + 1u : region.begin));
        *end = reinterpret_cast<void*>(static_cast<std::uintptr_t>(fixture.calls == fixture.shortEndOnCall ? requested + 1u : fixture.calls == fixture.tearOnCall ? region.end - 1u : region.end));
        *protection = region.protection;
        return 0;
    }
    return -1;
}

VideoOutSurfaceProtectionOps ops(Fixture& fixture) { return {&fixture, query}; }

Fixture mapped(std::uint64_t begin, std::uint64_t end, std::int32_t protection = 0x33) {
    Fixture fixture{};
    fixture.regions[0] = {begin, end, protection};
    fixture.count = 1u;
    return fixture;
}

void failsWithoutChangingOutput(Fixture& fixture, std::uint64_t address, const VideoOutBufferAttributes& attrs) {
    VerifiedVideoOutBuffer output{0xabcdefu, 77u};
    assert(!verifyVideoOutSurface(ops(fixture), address, attrs, output));
    assert(output.address == 0xabcdefu && output.allocationBytes == 77u);
}

}

extern "C" std::int32_t sceKernelQueryMemoryProtection(void* address, void** begin, void** end, std::int32_t* protection) { return query(nativeFixture, address, begin, end, protection); }

int main() {
    const auto fullHd = attributes(1920u, 1080u, 1920u);
    const std::uint64_t expectedFullHdBytes = 1920ull * 1088u * 4u;
    Fixture largerMapping = mapped(Base - PageBytes, Base + expectedFullHdBytes + PageBytes);
    VerifiedVideoOutBuffer verified{};
    assert(verifyVideoOutSurface(ops(largerMapping), Base, fullHd, verified));
    assert(verified.address == Base && verified.allocationBytes == expectedFullHdBytes);
    assert(largerMapping.calls == 2u * ((expectedFullHdBytes + PageBytes - 1u) / PageBytes));

    Fixture split{};
    split.regions[0] = {Base, Base + PageBytes, 0x33};
    split.regions[1] = {Base + PageBytes, Base + 2u * PageBytes, 0x30};
    split.count = 2u;
    assert(verifyVideoOutSurface(ops(split), Base, attributes(), verified));
    assert(verified.allocationBytes == 128u * 48u * 4u && split.calls == 4u);

    Fixture partialPage = mapped(Base, Base + PageBytes, 0x30);
    assert(verifyVideoOutSurface(ops(partialPage), Base + 0x100u, attributes(16u, 16u, 128u), verified));
    assert(verified.address == Base + 0x100u && verified.allocationBytes == 8192u && partialPage.calls == 2u);

    Fixture crossingPages = mapped(Base, Base + 2u * PageBytes, 0x30);
    assert(verifyVideoOutSurface(ops(crossingPages), Base + 0x3000u, attributes(16u, 16u, 128u), verified));
    assert(verified.address == Base + 0x3000u && verified.allocationBytes == 8192u && crossingPages.calls == 4u);

    Fixture gap{};
    gap.regions[0] = {Base, Base + PageBytes, 0x33};
    gap.regions[1] = {Base + 2u * PageBytes, Base + 3u * PageBytes, 0x33};
    gap.count = 2u;
    failsWithoutChangingOutput(gap, Base, attributes());
    assert(gap.calls == 3u);

    Fixture mixedProtection = split;
    mixedProtection.calls = 0u;
    mixedProtection.regions[1].protection = 0x13;
    failsWithoutChangingOutput(mixedProtection, Base, attributes());
    assert(mixedProtection.calls == 4u);

    Fixture cpuOnly = mapped(Base, Base + PageBytes, 0x03);
    failsWithoutChangingOutput(cpuOnly, Base, attributes(16u, 16u, 128u));
    assert(cpuOnly.calls == 2u);

    Fixture torn = mapped(Base, Base + PageBytes, 0x33);
    torn.tearOnCall = 2u;
    failsWithoutChangingOutput(torn, Base, attributes(16u, 16u, 128u));
    assert(torn.calls == 2u);

    Fixture misreportedBegin = mapped(Base, Base + PageBytes);
    misreportedBegin.falseBeginOnCall = 1u;
    failsWithoutChangingOutput(misreportedBegin, Base, attributes(16u, 16u, 128u));

    Fixture shortRegion = mapped(Base, Base + PageBytes);
    shortRegion.shortEndOnCall = 1u;
    failsWithoutChangingOutput(shortRegion, Base, attributes(16u, 16u, 128u));

    Fixture failedQuery = mapped(Base, Base + PageBytes);
    failedQuery.failOnCall = 2u;
    failsWithoutChangingOutput(failedQuery, Base, attributes(16u, 16u, 128u));

    Fixture invalid = mapped(Base, Base + PageBytes);
    auto hugePitch = attributes(16u, std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max());
    failsWithoutChangingOutput(invalid, Base, hugePitch);
    failsWithoutChangingOutput(invalid, MaximumGpuAddress - 0x1000u, attributes(16u, 16u, 128u));
    failsWithoutChangingOutput(invalid, MaximumGpuAddress, attributes(16u, 16u, 128u));
    failsWithoutChangingOutput(invalid, Base + 1u, attributes(16u, 16u, 128u));
    assert(invalid.calls == 0u);

    Fixture lastValid = mapped(MaximumGpuAddress - PageBytes, MaximumGpuAddress, 0x30);
    assert(verifyVideoOutSurface(ops(lastValid), MaximumGpuAddress - 8192u, attributes(16u, 16u, 128u), verified));
    assert(verified.address == MaximumGpuAddress - 8192u && verified.allocationBytes == 8192u);

    Fixture native = mapped(Base, Base + PageBytes, 0x33);
    nativeFixture = &native;
    assert(verifyVideoOutSurface(makeNativeVideoOutSurfaceProtectionOps(), Base, attributes(16u, 16u, 128u), verified));
    assert(native.calls == 2u);
}
