#include "platform/ps4/game/EarlyModuleAddressProbe.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

using namespace Winshipping::Ps4::Game;

namespace {

struct Fixture {
    std::uint32_t preparations{};
    std::uint32_t extendedCalls{};
    std::uint32_t standardCalls{};
    bool rejectGnmPrepare{};
    bool rejectGnmExtended{};

    static std::int32_t prepare(void* raw, EarlyModuleAddressKind kind, EarlyModuleAddressEntry& output) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.preparations;
        output.pid = 133;
        output.imageBase = 0x400000u;
        if (kind == EarlyModuleAddressKind::VideoOutRegister) {
            output.thunk = 0x0D7859A0u;
            output.slot = 0x110AEAC8u;
            output.target = 0x80045F620u;
        } else if (kind == EarlyModuleAddressKind::GnmSubmitAndFlip) {
            output.thunk = 0x0D78D620u;
            output.slot = 0x110B2908u;
            output.target = 0x800475690u;
        } else {
            output.target = 0x8006A1420u;
        }
        if (kind == EarlyModuleAddressKind::GnmSubmitAndFlip && self.rejectGnmPrepare) return -7;
        return 0;
    }

    static std::int32_t extended(void* raw, std::uint64_t target, std::uint32_t flags, Winshipping::Ps4::Ingame::KernelModuleInfoExAbi& output) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.extendedCalls;
        assert(flags == 1u && output.size == 424u);
        if (target == 0x800475690u && self.rejectGnmExtended) return -8;
        const bool video = target == 0x80045F620u;
        const bool callback = target == 0x8006A1420u;
        const char* name = video ? "libSceVideoOut.sprx" : callback ? "Winshipping.prx" : "libSceGnmDriverForNeoMode.sprx";
        std::memcpy(output.name, name, std::strlen(name) + 1u);
        output.id = video ? 11 : callback ? 13 : 12;
        output.segmentInfo[0] = {reinterpret_cast<void*>(video ? 0x800454000u : callback ? 0x8006A0000u : 0x800474000u), 0x40000u, 5};
        output.segmentCount = 1u;
        output.ref_count = 3u;
        return 0;
    }

    static std::int32_t standard(void* raw, std::int32_t id, EarlyModuleEntry& output) {
        auto& self = *static_cast<Fixture*>(raw);
        ++self.standardCalls;
        assert(id == 11 || id == 12 || id == 13);
        output.fingerprint[0] = static_cast<std::uint8_t>(id);
        output.segmentCount = 1u;
        return 0;
    }

    EarlyModuleAddressProbeOps ops() { return {this, prepare, extended, standard}; }
};

}

int main() {
    static_assert(sizeof(Winshipping::Ps4::Ingame::KernelModuleInfoExAbi) == 424u);
    static_assert(offsetof(Winshipping::Ps4::Ingame::KernelModuleInfoExAbi, segmentInfo) == 352u);
    EarlyModuleAddressProbe output{};
    Fixture fixture{};
    assert(captureEarlyModuleAddressProbe(output, fixture.ops()));
    assert(output.phase.load(std::memory_order_acquire) == 2u);
    assert(fixture.preparations == 3u && fixture.extendedCalls == 3u && fixture.standardCalls == 3u);
    assert(output.entries[0].kind == EarlyModuleAddressKind::VideoOutRegister && output.entries[0].extendedResult == 0 && output.entries[0].standardResult == 0);
    assert(output.entries[0].extended.id == 11 && std::strcmp(output.entries[0].extended.name, "libSceVideoOut.sprx") == 0 && output.entries[0].standard.fingerprint[0] == 11u);
    assert(output.entries[1].kind == EarlyModuleAddressKind::GnmSubmitAndFlip && output.entries[1].extended.id == 12 && output.entries[1].standard.fingerprint[0] == 12u);
    assert(output.entries[2].kind == EarlyModuleAddressKind::CallbackVideoOutRegister && output.entries[2].thunk == 0u && output.entries[2].slot == 0u && output.entries[2].target == 0x8006A1420u);
    assert(output.entries[2].extended.id == 13 && std::strcmp(output.entries[2].extended.name, "Winshipping.prx") == 0 && output.entries[2].standard.fingerprint[0] == 13u);
    assert(!captureEarlyModuleAddressProbe(output, fixture.ops()) && fixture.extendedCalls == 3u);

    EarlyModuleAddressProbe rejected{};
    Fixture failed{};
    failed.rejectGnmPrepare = true;
    assert(!captureEarlyModuleAddressProbe(rejected, failed.ops()));
    assert(rejected.entries[0].standardResult == 0 && rejected.entries[1].preflightResult == -7 && rejected.entries[1].extendedResult == EarlyModuleAddressNotCalled && failed.extendedCalls == 2u);
    assert(rejected.entries[2].standardResult == 0 && rejected.entries[2].extended.id == 13);

    EarlyModuleAddressProbe denied{};
    Fixture deniedFixture{};
    deniedFixture.rejectGnmExtended = true;
    assert(!captureEarlyModuleAddressProbe(denied, deniedFixture.ops()));
    assert(denied.entries[1].extendedResult == -8 && denied.entries[1].standardResult == EarlyModuleAddressNotCalled && deniedFixture.standardCalls == 2u);
    assert(denied.entries[2].standardResult == 0 && denied.entries[2].extended.id == 13);
}
