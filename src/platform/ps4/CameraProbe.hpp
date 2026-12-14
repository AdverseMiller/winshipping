#pragma once

#include "memory/ProcessMemory.hpp"
#include "overlay/Projection.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace Winshipping::Ps4 {

struct CameraSnapshot {
    Overlay::CameraView view;
    std::uint64_t localController{};
    std::uint64_t localPawn{};
};

std::optional<CameraSnapshot> probeCamera(ProcessMemory& memory, const WorldProbe& world, std::string& error);

}
