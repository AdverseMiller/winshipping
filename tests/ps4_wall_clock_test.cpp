#include "platform/ps4/display/shell/runtime/WallClock.hpp"

#include <cassert>
#include <cstdint>

int main() {
    using Winshipping::Ps4::Shell::wallMicrosecondsFromTicks;
    std::uint64_t microseconds{};
    assert(wallMicrosecondsFromTicks(4000000000ULL, 1600000000ULL, microseconds) && microseconds == 2500000ULL);
    assert(wallMicrosecondsFromTicks(960000000ULL, 1600000000ULL, microseconds) && microseconds == 600000ULL);
    assert(!wallMicrosecondsFromTicks(1, 0, microseconds));
    assert(!wallMicrosecondsFromTicks(UINT64_MAX, 1000000ULL, microseconds));
}
