#include "platform/ps4/display/shell/runtime/CannonNoSweepPlan.hpp"

#include <cassert>
#include <cmath>
#include <limits>

int main() {
    using Winshipping::Overlay::Vector3;
    using Winshipping::Ps4::Shell::planCannonNoSweepStep;
    const Vector3 start{0.0, 0.0, 200.0};
    const Vector3 chest{1000.0, 0.0, 500.0};
    const auto first = planCannonNoSweepStep(start, chest);
    assert(first && !first->arrived && first->destination.x == 75.0 && first->destination.y == 0.0 && first->destination.z == 200.0 && first->remainingCentimeters == 925.0);
    const auto final = planCannonNoSweepStep(Vector3{475.0, 0.0, 200.0}, chest);
    assert(final && !final->arrived && final->destination.x == 500.0 && final->remainingCentimeters == 500.0);
    const auto stopped = planCannonNoSweepStep(final->destination, chest);
    assert(stopped && stopped->arrived && stopped->destination.x == 500.0);
    assert(!planCannonNoSweepStep(Vector3{std::numeric_limits<double>::infinity(), 0.0, 0.0}, chest));
    assert(!planCannonNoSweepStep(start, chest, 0.0));
}
