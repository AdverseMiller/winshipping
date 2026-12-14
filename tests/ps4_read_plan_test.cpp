#include "platform/ps4/ReadPlan.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <vector>

int main() {
    using Winshipping::Ps4::ReadSpan;
    const auto readable = [](std::uint64_t address, std::size_t size) { return address >= 0x1000 && address + size <= 0x2000; };
    const std::vector<ReadSpan> spans{{0x1200, 8, 2}, {0x1000, 8, 0}, {0x1010, 8, 1}, {0x1800, 8, 3}, {0x1810, 8, 4}};
    const auto groups = Winshipping::Ps4::planReadGroups(spans, readable, 256, 16);
    assert(groups && groups->size() == 3);
    assert((*groups)[0].begin == 0x1000 && (*groups)[0].end == 0x1018 && ((*groups)[0].requests == std::vector<std::size_t>{0, 1}));
    assert((*groups)[1].begin == 0x1200 && (*groups)[1].end == 0x1208 && ((*groups)[1].requests == std::vector<std::size_t>{2}));
    assert((*groups)[2].begin == 0x1800 && (*groups)[2].end == 0x1818 && ((*groups)[2].requests == std::vector<std::size_t>{3, 4}));
    const auto limited = Winshipping::Ps4::planReadGroups({{0x1100, 8, 0}, {0x1110, 8, 1}}, [](std::uint64_t address, std::size_t size) { return address + size <= 0x1110; }, 256, 16);
    assert(limited && limited->size() == 2);
    const auto overlapping = Winshipping::Ps4::planReadGroups({{0x1000, 16, 0}, {0x1008, 16, 1}}, readable, 256, 0);
    assert(overlapping && overlapping->size() == 1 && (*overlapping)[0].begin == 0x1000 && (*overlapping)[0].end == 0x1018);
    const auto overflow = Winshipping::Ps4::planReadGroups({{std::numeric_limits<std::uint64_t>::max() - 3, 8, 0}}, readable);
    assert(!overflow);

    std::uint8_t first[8]{};
    std::uint8_t second[8]{};
    std::vector<ReadRequest> requests{{0x1000, MutableBytes{first, sizeof(first)}}, {0x1010, MutableBytes{second, sizeof(second)}}};
    std::size_t calls{};
    const auto copy = [&](std::uint64_t address, MutableBytes output) {
        ++calls;
        for (std::size_t index = 0; index < output.size(); ++index) output.data()[index] = static_cast<std::uint8_t>(address + index);
        return true;
    };
    assert(Winshipping::Ps4::executeReadGroups({(*groups)[0]}, MutableReadRequests{requests}, copy));
    assert(calls == 1 && first[0] == 0 && first[7] == 7 && second[0] == 0x10 && second[7] == 0x17);
    calls = 0;
    const auto fallback = [&](std::uint64_t address, MutableBytes output) {
        ++calls;
        if (output.size() > 8) return false;
        for (std::size_t index = 0; index < output.size(); ++index) output.data()[index] = static_cast<std::uint8_t>(address + index);
        return true;
    };
    assert(Winshipping::Ps4::executeReadGroups({(*groups)[0]}, MutableReadRequests{requests}, fallback));
    assert(calls == 3 && first[0] == 0 && second[0] == 0x10);
    std::cout << "PS4 read plan tests passed\n";
}
