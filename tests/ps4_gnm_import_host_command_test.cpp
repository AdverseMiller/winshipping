#include "platform/ps4/display/trace/GnmImportHostCommand.hpp"

#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr std::uint64_t ImageBase = 0x32000000;
constexpr std::uint64_t ImageSize = 0x15628000;
constexpr std::uint64_t ThunkRva = 0x0D38D620;
constexpr std::uint64_t SlotRva = 0x10CB2908;
constexpr std::uint64_t LibraryBase = 0x800474000;

struct Fixture {
    std::uint64_t base{ImageBase};
    std::uint64_t libraryBase{LibraryBase};
    std::map<std::uint64_t, std::vector<std::uint8_t>> regions;
    std::vector<Winshipping::Ps4::MemoryMap> mappings;
    int verifyCalls{};
    int slotReads{};
    int failVerifyCall{};
    bool changeTargetOnSecondRead{};
    bool changeMapBeforeSecondSample{};
    bool changeMapAfterSecondVerify{};

    void region(std::uint64_t address, std::size_t length) { regions.emplace(address, std::vector<std::uint8_t>(length)); }

    template <class T> void set(std::uint64_t address, std::size_t offset, T value) {
        auto& bytes = regions.at(address);
        assert(offset <= bytes.size() && sizeof(value) <= bytes.size() - offset);
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    static bool read(void* context, std::uint64_t address, void* output, std::size_t length) {
        auto& fixture = *static_cast<Fixture*>(context);
        if (address == fixture.base + SlotRva) {
            ++fixture.slotReads;
            if (fixture.changeTargetOnSecondRead && fixture.slotReads == 2) fixture.set<std::uint64_t>(address, 0, fixture.libraryBase + 0x6A0);
        }
        const auto region = fixture.regions.find(address);
        if (region == fixture.regions.end() || length > region->second.size()) return false;
        std::memcpy(output, region->second.data(), length);
        return true;
    }

    static bool verify(void* context, std::string& error) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.verifyCalls;
        if (fixture.verifyCalls == fixture.failVerifyCall) { error = "foreground identity changed"; return false; }
        if (fixture.changeMapBeforeSecondSample && fixture.verifyCalls == 2) fixture.mappings.back().end += 0x1000;
        if (fixture.changeMapAfterSecondVerify && fixture.verifyCalls == 3) fixture.mappings.back().protection = 3;
        return true;
    }

    static bool maps(void* context, std::vector<Winshipping::Ps4::MemoryMap>& output) {
        output = static_cast<Fixture*>(context)->mappings;
        return true;
    }
};

Fixture fixture(std::uint64_t base = ImageBase, std::uint64_t libraryBase = LibraryBase) {
    Fixture data;
    data.base = base;
    data.libraryBase = libraryBase;
    data.mappings = {{base, base + 0xEA30000, 0, 5, "executable"}, {base + 0xEC00000, base + 0x10E00000, 0, 1, "executable"}, {base + 0x10F00000, base + ImageSize, 0, 3, "executable"}, {libraryBase, libraryBase + 0xC000, 0, 5, "libSceGnmDriverForNeoMode.sprx"}};
    const auto build = Offsets::BuildString;
    data.region(base + Offsets::BuildStringRva, (build.size() + 1u) * 2u);
    for (std::size_t index = 0; index < build.size(); ++index) data.set<std::uint8_t>(base + Offsets::BuildStringRva, index * 2u, static_cast<std::uint8_t>(build[index]));
    data.region(base + ThunkRva, 16);
    data.set<std::uint8_t>(base + ThunkRva, 0, 0xFF);
    data.set<std::uint8_t>(base + ThunkRva, 1, 0x25);
    data.set<std::int32_t>(base + ThunkRva, 2, static_cast<std::int32_t>(SlotRva - ThunkRva - 6u));
    for (std::size_t index = 6; index < 16; ++index) data.set<std::uint8_t>(base + ThunkRva, index, 0xCC);
    data.region(base + SlotRva, 8);
    data.set<std::uint64_t>(base + SlotRva, 0, libraryBase + 0x1690);
    return data;
}

Winshipping::Ps4::ProcessInfo process() { return {137, "eboot.bin", "CUSA07022", "05.28"}; }

bool run(Fixture& data, std::ostringstream& output, std::string& error, const Winshipping::Ps4::ProcessInfo& target = process()) {
    return Winshipping::Ps4::Display::Trace::printGnmSubmitImportCandidate(target, data.base, ImageSize, {&data, Fixture::read, Fixture::verify, Fixture::maps}, output, error);
}

}

int main() {
    std::ostringstream output;
    std::string error;
    auto data = fixture();
    assert(run(data, output, error));
    assert(error.empty() && data.verifyCalls == 3 && data.slotReads == 2);
    assert(output.str().find("slot_protection=0x1 read_only=1") != std::string::npos);
    assert(output.str().find("target_module=libSceGnmDriverForNeoMode.sprx") != std::string::npos);
    assert(output.str().find("target=0x800475690") != std::string::npos && output.str().find("target_map_offset=0x1690") != std::string::npos);

    data = fixture(0x00400000, 0x900004000);
    output.str("");
    assert(run(data, output, error));
    assert(output.str().find("image=0x400000") != std::string::npos);
    assert(output.str().find("target=0x900005690") != std::string::npos);

    data = fixture();
    output.str("");
    auto wrong = process();
    wrong.version = "05.29";
    assert(!run(data, output, error, wrong) && data.verifyCalls == 0 && output.str().empty());
    data = fixture();
    output.str("");
    data.set<std::uint8_t>(data.base + Offsets::BuildStringRva, 0, 'X');
    assert(!run(data, output, error) && data.verifyCalls == 1 && output.str().empty());
    data = fixture();
    output.str("");
    data.set<std::uint8_t>(data.base + ThunkRva, 6, 0x90);
    assert(!run(data, output, error) && output.str().empty());
    data = fixture();
    output.str("");
    data.set<std::int32_t>(data.base + ThunkRva, 2, 0);
    assert(!run(data, output, error) && output.str().empty());
    data = fixture();
    output.str("");
    data.mappings[1].protection = 3;
    assert(!run(data, output, error) && output.str().empty());
    data = fixture();
    output.str("");
    data.mappings.back().name = "libSceGnmDriver.sprx";
    assert(!run(data, output, error) && output.str().empty());
    data = fixture();
    output.str("");
    data.mappings.back().protection = 3;
    assert(!run(data, output, error) && output.str().empty());
    data = fixture();
    output.str("");
    data.set<std::uint64_t>(data.base + SlotRva, 0, data.libraryBase + 0x6A0);
    assert(!run(data, output, error) && output.str().empty());
    data = fixture();
    output.str("");
    data.changeTargetOnSecondRead = true;
    assert(!run(data, output, error) && data.slotReads == 2 && output.str().empty());
    data = fixture();
    output.str("");
    data.changeMapBeforeSecondSample = true;
    assert(!run(data, output, error) && data.verifyCalls == 3 && output.str().empty());
    data = fixture();
    output.str("");
    data.changeMapAfterSecondVerify = true;
    assert(!run(data, output, error) && data.verifyCalls == 3 && output.str().empty());
    data = fixture();
    output.str("");
    data.failVerifyCall = 3;
    assert(!run(data, output, error) && error == "foreground identity changed" && output.str().empty());
    data = fixture();
    output.str("");
    data.failVerifyCall = 2;
    assert(!run(data, output, error) && error == "foreground identity changed" && data.slotReads == 1 && output.str().empty());
}
