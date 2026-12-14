#include "platform/ps4/display/VideoOutManagerProbe.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string_view>
#include <vector>

using Winshipping::Ps4::Display::ManagerProbeError;
using Winshipping::Ps4::Display::probeVideoOutManager;

namespace {

constexpr std::uint64_t ImageBase = 0x32000000;
constexpr std::uint64_t Manager = 0x1000001000;
constexpr std::uint64_t Array = 0x1000002000;
constexpr std::uint64_t FirstEntry = 0x1000003000;
constexpr std::uint64_t SecondEntry = 0x1000004000;
constexpr std::uint64_t FirstSurface = 0x2000000000;
constexpr std::uint64_t SecondSurface = 0x2001000000;

struct Fixture {
    std::map<std::uint64_t, std::vector<std::uint8_t>> regions;

    void region(std::uint64_t address, std::size_t length) { regions.emplace(address, std::vector<std::uint8_t>(length)); }

    template <class T> void set(std::uint64_t base, std::size_t offset, T value) {
        auto& bytes = regions.at(base);
        assert(offset <= bytes.size() && sizeof(value) <= bytes.size() - offset);
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    static bool read(void *context, std::uint64_t address, void *output, std::size_t length) {
        auto& fixture = *static_cast<Fixture *>(context);
        for (const auto& [base, bytes] : fixture.regions) {
            if (address >= base && address - base <= bytes.size() && length <= bytes.size() - (address - base)) {
                std::memcpy(output, bytes.data() + (address - base), length);
                return true;
            }
        }
        return false;
    }
};

Fixture fixture() {
    Fixture data;
    constexpr std::string_view build = "++Fortnite+Release-43.11-CL-60687381";
    data.region(ImageBase + 0xD4C119C, (build.size() + 1u) * 2u);
    for (std::size_t index = 0; index < build.size(); ++index) data.set<std::uint8_t>(ImageBase + 0xD4C119C, index * 2u, static_cast<std::uint8_t>(build[index]));
    data.region(ImageBase + 0x1541B068, 8);
    data.set<std::uint64_t>(ImageBase + 0x1541B068, 0, Manager);
    data.region(Manager, 0xC0);
    data.set<std::uint64_t>(Manager, 0, ImageBase + 0x0EF2D870);
    data.set<std::uint32_t>(Manager, 0x78, 1920);
    data.set<std::uint32_t>(Manager, 0x7C, 1080);
    data.set<std::int32_t>(Manager, 0x88, 3);
    data.set<std::int32_t>(Manager, 0x8C, 1);
    data.set<std::uint64_t>(Manager, 0x90, Array);
    data.set<std::uint32_t>(Manager, 0x98, 2);
    data.set<std::uint8_t>(Manager, 0xBC, 0);
    data.region(Array, 16);
    data.set<std::uint64_t>(Array, 0, FirstEntry);
    data.set<std::uint64_t>(Array, 8, SecondEntry);
    data.region(FirstEntry, 0xB8);
    data.region(SecondEntry, 0xB8);
    data.set<std::uint32_t>(FirstEntry, 0x90, (1920u - 1u) << 13u);
    data.set<std::uint32_t>(SecondEntry, 0x90, (1920u - 1u) << 13u);
    data.set<std::uint64_t>(FirstEntry, 0xB0, FirstSurface);
    data.set<std::uint64_t>(SecondEntry, 0xB0, SecondSurface);
    return data;
}

}

int main() {
    auto data = fixture();
    const auto valid = probeVideoOutManager(ImageBase, Fixture::read, &data);
    assert(valid);
    assert(valid.candidate.managerAddress == Manager);
    assert(valid.candidate.handle == 3);
    assert(valid.candidate.inferredRegistrationGroup && *valid.candidate.inferredRegistrationGroup == 1);
    assert(valid.candidate.width == 1920 && valid.candidate.height == 1080);
    assert(valid.candidate.inferredPixelFormat == 0x88000000u);
    assert(valid.candidate.inferredTilingMode == 0);
    assert(valid.candidate.bufferCount == 2);
    assert(valid.candidate.buffers[0].surfaceAddress == FirstSurface && valid.candidate.buffers[0].inferredPixelPitch == 1920);
    assert(valid.candidate.buffers[1].surfaceAddress == SecondSurface);

    data.set<std::int32_t>(Manager, 0x8C, 0);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).candidate.inferredRegistrationGroup == 0);
    data.set<std::int32_t>(Manager, 0x8C, 3);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).candidate.inferredRegistrationGroup == 3);
    data.set<std::int32_t>(Manager, 0x8C, -1);
    assert(!probeVideoOutManager(ImageBase, Fixture::read, &data).candidate.inferredRegistrationGroup);
    data.set<std::int32_t>(Manager, 0x8C, 4);
    assert(!probeVideoOutManager(ImageBase, Fixture::read, &data).candidate.inferredRegistrationGroup);

    data.set<std::uint8_t>(Manager, 0xBC, 1);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).candidate.inferredPixelFormat == 0x88740000u);
    data.set<std::uint8_t>(Manager, 0xBC, 2);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::InvalidFormatSelector);

    data = fixture();
    data.set<std::uint64_t>(ImageBase + 0x1541B068, 0, 0);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::InvalidManagerPointer);
    data = fixture();
    data.set<std::uint64_t>(ImageBase + 0x1541B068, 0, 0x1000005000);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::UnreadableManager);
    data = fixture();
    data.set<std::uint64_t>(Manager, 0, ImageBase + 0x0EF2D878);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::VtableMismatch);
    data = fixture();
    data.set<std::uint8_t>(ImageBase + 0xD4C119C, 0, 'X');
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::BuildMismatch);
    data = fixture();
    data.set<std::uint32_t>(Manager, 0x98, 9);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::InvalidBufferCount);
    data = fixture();
    data.set<std::uint32_t>(SecondEntry, 0x90, (2048u - 1u) << 13u);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::InvalidPitch);
    data = fixture();
    data.set<std::uint64_t>(SecondEntry, 0xB0, FirstSurface);
    assert(probeVideoOutManager(ImageBase, Fixture::read, &data).error == ManagerProbeError::InvalidSurface);
}
