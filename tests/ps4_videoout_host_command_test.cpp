#include "platform/ps4/display/VideoOutHostCommand.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::uint64_t ImageBase = 0x32000000;
constexpr std::uint64_t Manager = 0x1000001000;
constexpr std::uint64_t Array = 0x1000002000;
constexpr std::uint64_t Entry = 0x1000003000;
constexpr std::uint64_t Surface = 0x2000000000;

struct Fixture {
    std::map<std::uint64_t, std::vector<std::uint8_t>> regions;
    int verifyCalls{};
    int managerReads{};
    bool failFirstVerify{};
    bool failSecondVerify{};
    bool changeManagerOnSecondRead{};
    bool changeGroupOnSecondRead{};

    void region(std::uint64_t address, std::size_t length) { regions.emplace(address, std::vector<std::uint8_t>(length)); }

    template <class T> void set(std::uint64_t base, std::size_t offset, T value) {
        auto& bytes = regions.at(base);
        assert(offset <= bytes.size() && sizeof(value) <= bytes.size() - offset);
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    static bool read(void* context, std::uint64_t address, void* output, std::size_t length) {
        auto& fixture = *static_cast<Fixture*>(context);
        if (address == Manager) {
            ++fixture.managerReads;
            if (fixture.changeManagerOnSecondRead && fixture.managerReads == 2) fixture.set<std::uint8_t>(Manager, 0xBC, 1);
            if (fixture.changeGroupOnSecondRead && fixture.managerReads == 2) fixture.set<std::int32_t>(Manager, 0x8C, 2);
        }
        for (const auto& [base, bytes] : fixture.regions) {
            if (address >= base && address - base <= bytes.size() && length <= bytes.size() - (address - base)) {
                std::memcpy(output, bytes.data() + (address - base), length);
                return true;
            }
        }
        return false;
    }

    static bool verify(void* context, std::string& error) {
        auto& fixture = *static_cast<Fixture*>(context);
        ++fixture.verifyCalls;
        if ((fixture.verifyCalls == 1 && fixture.failFirstVerify) || (fixture.verifyCalls == 2 && fixture.failSecondVerify)) { error = "identity changed"; return false; }
        return true;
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
    data.set<std::uint32_t>(Manager, 0x98, 1);
    data.region(Array, 8);
    data.set<std::uint64_t>(Array, 0, Entry);
    data.region(Entry, 0xB8);
    data.set<std::uint32_t>(Entry, 0x90, (1920u - 1u) << 13u);
    data.set<std::uint64_t>(Entry, 0xB0, Surface);
    return data;
}

Winshipping::Ps4::ProcessInfo process() { return {71, "eboot.bin", "CUSA07022", "05.28"}; }

bool run(Fixture& data, const Winshipping::Ps4::ProcessInfo& target, std::ostringstream& output, std::string& error) {
    return Winshipping::Ps4::Display::printVideoOutManagerCandidate(target, ImageBase, {&data, Fixture::read, Fixture::verify}, output, error);
}

}

int main() {
    auto data = fixture();
    std::ostringstream output;
    std::string error;
    assert(run(data, process(), output, error));
    assert(error.empty() && data.verifyCalls == 2 && data.managerReads == 2);
    assert(output.str().find("format_inferred=0x88000000") != std::string::npos);
    assert(output.str().find("registration_group_inferred=1") != std::string::npos);
    assert(output.str().find("pitch_inferred=1920") != std::string::npos);
    assert(output.str().find("registration_unverified=1 active_flip_unverified=1") != std::string::npos);

    data = fixture();
    output.str("");
    auto wrongTarget = process();
    wrongTarget.version = "05.29";
    assert(!run(data, wrongTarget, output, error) && data.verifyCalls == 0 && output.str().empty());
    data = fixture();
    output.str("");
    data.failFirstVerify = true;
    assert(!run(data, process(), output, error) && data.managerReads == 0 && output.str().empty());
    data = fixture();
    output.str("");
    data.failSecondVerify = true;
    assert(!run(data, process(), output, error) && data.verifyCalls == 2 && output.str().empty());
    data = fixture();
    output.str("");
    data.changeManagerOnSecondRead = true;
    assert(!run(data, process(), output, error) && error == "PS4 VideoOut manager candidate changed between samples" && output.str().empty());
    data = fixture();
    output.str("");
    data.changeGroupOnSecondRead = true;
    assert(!run(data, process(), output, error) && error == "PS4 VideoOut manager candidate changed between samples" && output.str().empty());
    data = fixture();
    output.str("");
    data.set<std::int32_t>(Manager, 0x8C, -1);
    assert(run(data, process(), output, error) && output.str().find("registration_group_inferred=unknown") != std::string::npos && output.str().find("registration_unverified=1") != std::string::npos);
}
