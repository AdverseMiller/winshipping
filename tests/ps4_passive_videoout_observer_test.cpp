#include "platform/ps4/display/ingame/PassiveVideoOutObserver.hpp"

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
    std::int32_t result{};
    unsigned registers{};
    unsigned unregisters{};
    unsigned closes{};

    static bool copy(void* context, const void* source, void* output, std::size_t bytes) {
        auto& fixture = *static_cast<Fixture*>(context);
        if (source == fixture.pointers.data() && bytes == sizeof(fixture.pointers)) { std::memcpy(output, source, bytes); return true; }
        if (source == &fixture.attributes && bytes == sizeof(fixture.attributes)) { std::memcpy(output, source, bytes); return true; }
        return false;
    }

    static std::int32_t query(void*, void* address, void** begin, void** end, std::int32_t* protection) {
        const auto cursor = reinterpret_cast<std::uintptr_t>(address);
        for (const std::uintptr_t surface : {FirstSurface, SecondSurface}) {
            if (cursor < surface || cursor >= surface + SurfaceBytes) continue;
            *begin = reinterpret_cast<void*>(surface);
            *end = reinterpret_cast<void*>(surface + SurfaceBytes);
            *protection = 0x33;
            return 0;
        }
        return -1;
    }

    static std::int32_t registerCall(void* context, const PassiveVideoOutRegisterArgs& args) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.registers;
        assert(args.handle == 7 && args.startIndex == 0 && args.addresses == fixture.pointers.data() && args.count == 2 && args.attributes == &fixture.attributes && args.gpuMode == GpuMode::Base);
        return fixture.result;
    }

    static std::int32_t unregisterCall(void* context, const PassiveVideoOutUnregisterArgs& args) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.unregisters;
        assert(args.handle == 7 && args.group == 3);
        return fixture.result;
    }

    static std::int32_t closeCall(void* context, const PassiveVideoOutCloseArgs& args) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.closes;
        assert(args.handle == 7);
        return fixture.result;
    }

    PassiveVideoOutRegisterArgs registerArgs() { return {7, 0, pointers.data(), 2, &attributes, GpuMode::Base}; }
    PassiveVideoOutRegisterOriginal registerOriginal() { return {this, registerCall}; }
    VideoOutRegistrationReadOps readOps() { return {this, copy}; }
    VideoOutSurfaceProtectionOps protectionOps() { return {this, query}; }
};

}

int main() {
    Fixture fixture;
    fixture.result = 3;
    VideoOutRegistrationTracker tracker;
    RegisteredSurface surface{};
    const auto valid = observePassiveVideoOutRegister(tracker, fixture.registerArgs(), fixture.registerOriginal(), fixture.readOps(), fixture.protectionOps());
    assert(valid.originalCalled && valid.originalResult == 3 && valid.registrationVerified && fixture.registers == 1u);
    assert(tracker.trySnapshot(7, 1, surface) && surface.address == Fixture::SecondSurface && surface.registrationGroup == 3);

    const auto noOriginal = observePassiveVideoOutRegister(tracker, fixture.registerArgs(), {}, fixture.readOps(), fixture.protectionOps());
    assert(!noOriginal.originalCalled && fixture.registers == 1u && tracker.trySnapshot(7, 1, surface));

    fixture.result = -1;
    const auto failedUnregister = observePassiveVideoOutUnregister(tracker, {7, 3}, {&fixture, Fixture::unregisterCall});
    assert(failedUnregister.originalCalled && failedUnregister.originalResult == -1 && fixture.unregisters == 1u && !tracker.trySnapshot(7, 1, surface));
    fixture.result = 3;
    assert(observePassiveVideoOutRegister(tracker, fixture.registerArgs(), fixture.registerOriginal(), fixture.readOps(), fixture.protectionOps()).registrationVerified);
    fixture.result = 0;
    const auto unregistered = observePassiveVideoOutUnregister(tracker, {7, 3}, {&fixture, Fixture::unregisterCall});
    assert(unregistered.originalCalled && unregistered.originalResult == 0 && fixture.unregisters == 2u && !tracker.trySnapshot(7, 1, surface));

    assert(observePassiveVideoOutRegister(tracker, fixture.registerArgs(), fixture.registerOriginal(), fixture.readOps(), fixture.protectionOps()).registrationVerified);
    fixture.result = -1;
    const auto failedClose = observePassiveVideoOutClose(tracker, {7}, {&fixture, Fixture::closeCall});
    assert(failedClose.originalCalled && failedClose.originalResult == -1 && fixture.closes == 1u && !tracker.trySnapshot(7, 1, surface));
    fixture.result = 3;
    assert(observePassiveVideoOutRegister(tracker, fixture.registerArgs(), fixture.registerOriginal(), fixture.readOps(), fixture.protectionOps()).registrationVerified);
    fixture.result = 0;
    const auto closed = observePassiveVideoOutClose(tracker, {7}, {&fixture, Fixture::closeCall});
    assert(closed.originalCalled && closed.originalResult == 0 && fixture.closes == 2u && !tracker.trySnapshot(7, 1, surface));

    assert(observePassiveVideoOutRegister(tracker, fixture.registerArgs(), fixture.registerOriginal(), fixture.readOps(), fixture.protectionOps()).registrationVerified);
    fixture.result = -2;
    const auto failedRegister = observePassiveVideoOutRegister(tracker, fixture.registerArgs(), fixture.registerOriginal(), fixture.readOps(), fixture.protectionOps());
    assert(failedRegister.originalCalled && failedRegister.originalResult == -2 && !failedRegister.registrationVerified && !tracker.trySnapshot(7, 1, surface));
}
