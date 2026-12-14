#pragma once

#include "overlay/Projection.hpp"

#include <cstdint>
#include <optional>

namespace Winshipping::Linux {

struct FlightAxes {
    std::int8_t forward{};
    std::int8_t right{};
    std::int8_t vertical{};
};

std::optional<Overlay::Vector3> cameraRelativeFlightDirection(FlightAxes axes, double yawDegrees);

}
