#include "platform/linux/FlightDirection.hpp"

#include <cassert>
#include <cmath>
#include <limits>

namespace {

bool near(double left, double right) { return std::abs(left - right) < 0.000001; }

void expect(Winshipping::Linux::FlightAxes axes, double yaw, double x, double y, double z) {
    const auto direction = Winshipping::Linux::cameraRelativeFlightDirection(axes, yaw);
    assert(direction);
    assert(near(direction->x, x) && near(direction->y, y) && near(direction->z, z));
}

}

int main() {
    using Winshipping::Linux::FlightAxes;
    constexpr double diagonal = 0.7071067811865476;
    expect({1, 0, 0}, 0, 1, 0, 0);
    expect({-1, 0, 0}, 0, -1, 0, 0);
    expect({0, 1, 0}, 0, 0, 1, 0);
    expect({0, -1, 0}, 0, 0, -1, 0);
    expect({1, 0, 0}, 90, 0, 1, 0);
    expect({0, 1, 0}, 90, -1, 0, 0);
    expect({1, 0, 0}, 450, 0, 1, 0);
    expect({0, 0, 1}, 40, 0, 0, 1);
    expect({0, 0, -1}, 40, 0, 0, -1);
    expect({1, 1, 0}, 0, diagonal, diagonal, 0);
    expect({1, 0, 1}, 0, diagonal, 0, diagonal);
    expect({0, 0, 0}, 30, 0, 0, 0);
    assert(!Winshipping::Linux::cameraRelativeFlightDirection(FlightAxes{2, 0, 0}, 0));
    assert(!Winshipping::Linux::cameraRelativeFlightDirection(FlightAxes{1, 0, 0}, std::numeric_limits<double>::infinity()));
}
