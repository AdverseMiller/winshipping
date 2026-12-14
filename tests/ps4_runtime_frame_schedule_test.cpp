#include "platform/ps4/game/RuntimeFrameSchedule.hpp"

#include <cassert>
#include <chrono>

int main() {
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    using Winshipping::Ps4::Game::nextRuntimeFrameDeadline;
    const Clock::time_point start{1s};
    assert(nextRuntimeFrameDeadline(start, start + 10ms, 33ms) == start + 33ms);
    assert(nextRuntimeFrameDeadline(start, start + 33ms, 33ms) == start + 66ms);
    assert(nextRuntimeFrameDeadline(start + 33ms, start + 44ms, 33ms) == start + 66ms);
    assert(nextRuntimeFrameDeadline(start, start + 100ms, 33ms) == start + 132ms);
    assert(nextRuntimeFrameDeadline(start, start + 100ms, 0us) > start + 100ms);
}
