#include "platform/ps4/display/ingame/VideoOutRegistrationAdapter.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

using namespace Winshipping::Ps4::Ingame;

struct Fixture {
    static constexpr std::uintptr_t FirstSurface = 0x20000000u;
    static constexpr std::uintptr_t SecondSurface = 0x21000000u;
    static constexpr std::size_t SurfaceBytes = 1920u * 1088u * 4u;
    std::array<void*, 2> pointers{reinterpret_cast<void*>(FirstSurface), reinterpret_cast<void*>(SecondSurface)};
    VideoOutBufferAttributes attributes{static_cast<std::int32_t>(SdrTenBitVideoOutFormat), 0, 0, 1920, 1080, 1920, {0, 0}};
    unsigned pointerReads{};
    bool tearSecondRead{};
    bool failAttributeRead{};
    bool failSecondSurface{};
    bool driftDuringQuery{};

    static bool copy(void* context, const void* source, void* output, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(context);
        if (source == fixture.pointers.data() && bytes == sizeof(fixture.pointers)) {
            std::memcpy(output, fixture.pointers.data(), bytes);
            if (++fixture.pointerReads == 2 && fixture.tearSecondRead) static_cast<void**>(output)[0] = reinterpret_cast<void*>(FirstSurface + 256u);
            return true;
        }
        if (source == &fixture.attributes && bytes == sizeof(fixture.attributes) && !fixture.failAttributeRead) { std::memcpy(output, &fixture.attributes, bytes); return true; }
        return false;
    }

    static std::int32_t query(void* context, void* address, void** begin, void** end, std::int32_t* protection) {
        auto& fixture = *static_cast<Fixture*>(context);
        const auto cursor = reinterpret_cast<std::uintptr_t>(address);
        if (fixture.driftDuringQuery) {
            fixture.driftDuringQuery = false;
            fixture.pointers[0] = reinterpret_cast<void*>(FirstSurface + 256u);
        }
        for (const std::uintptr_t surface : {FirstSurface, SecondSurface}) {
            if (cursor < surface || cursor >= surface + SurfaceBytes) continue;
            if (surface == SecondSurface && fixture.failSecondSurface) return -1;
            *begin = reinterpret_cast<void*>(surface);
            *end = reinterpret_cast<void*>(surface + SurfaceBytes);
            *protection = 0x33;
            return 0;
        }
        return -1;
    }
};

}

int main() {
    Fixture fixture;
    VideoOutRegistrationTracker tracker;
    VideoOutRegisterCall call{0, 7, 0, 2, fixture.pointers.data(), &fixture.attributes, GpuMode::Base};
    const VideoOutRegistrationReadOps reads{&fixture, Fixture::copy};
    const VideoOutSurfaceProtectionOps protection{&fixture, Fixture::query};
    RegisteredSurface surface{};
    assert(observeVideoOutRegister(tracker, call, reads, protection));
    assert(tracker.trySnapshot(7, 1, surface) && surface.address == Fixture::SecondSurface && surface.pixelFormat == SdrTenBitVideoOutFormat && surface.bufferCount == 2);
    assert(surface.registrationGroup == 0);
    tracker.observeUnregister(0, 7, 0);
    assert(!tracker.stillCurrent(surface));
    call.result = 1;
    assert(observeVideoOutRegister(tracker, call, reads, protection));
    assert(tracker.trySnapshot(7, 1, surface) && surface.registrationGroup == 1);
    tracker.observeUnregister(0, 7, 0);
    assert(!tracker.stillCurrent(surface));
    assert(observeVideoOutRegister(tracker, call, reads, protection));
    assert(tracker.trySnapshot(7, 1, surface) && surface.registrationGroup == 1);
    tracker.observeUnregister(0, 7, 1);
    assert(!tracker.stillCurrent(surface));
    call.result = 0;
    assert(observeVideoOutRegister(tracker, call, reads, protection));

    fixture.pointerReads = 0;
    fixture.tearSecondRead = true;
    assert(!observeVideoOutRegister(tracker, call, reads, protection));
    assert(!tracker.trySnapshot(7, 1, surface));
    fixture.tearSecondRead = false;
    fixture.pointerReads = 0;
    assert(observeVideoOutRegister(tracker, call, reads, protection));

    fixture.failSecondSurface = true;
    assert(!observeVideoOutRegister(tracker, call, reads, protection));
    assert(!tracker.trySnapshot(7, 1, surface));
    fixture.failSecondSurface = false;
    assert(observeVideoOutRegister(tracker, call, reads, protection));

    fixture.driftDuringQuery = true;
    assert(!observeVideoOutRegister(tracker, call, reads, protection));
    assert(!tracker.trySnapshot(7, 1, surface));
    fixture.pointers[0] = reinterpret_cast<void*>(Fixture::FirstSurface);
    assert(observeVideoOutRegister(tracker, call, reads, protection));

    fixture.failAttributeRead = true;
    assert(!observeVideoOutRegister(tracker, call, reads, protection));
    assert(!tracker.trySnapshot(7, 1, surface));
    fixture.failAttributeRead = false;
    assert(observeVideoOutRegister(tracker, call, reads, protection));

    call.result = -1;
    assert(!observeVideoOutRegister(tracker, call, reads, protection));
    assert(!tracker.trySnapshot(7, 1, surface));
    call.result = 0;
    call.gpuMode = GpuMode::Unknown;
    assert(!observeVideoOutRegister(tracker, call, reads, protection));
    assert(!tracker.trySnapshot(7, 1, surface));
}
