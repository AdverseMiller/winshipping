#pragma once

#include "memory/ProcessMemory.hpp"
#include "overlay/Projection.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <chrono>
#include <cstdint>
#include <optional>

namespace Winshipping::Ps4::Shell {

std::optional<Overlay::Rotator> controlRotationToward(const Overlay::Vector3& camera, const Overlay::Vector3& target);
bool cameraFacesTarget(const Overlay::CameraView& camera, const Overlay::Vector3& target, double maximumErrorDegrees);

class CameraSnap {
  public:
    enum class Result : std::uint8_t { Pending, Ready, Failed };
    Result tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, std::uint64_t controller, std::uint64_t pawn, const Overlay::Vector3& target, std::chrono::steady_clock::time_point now);
    void reset();

  private:
    enum class Phase : std::uint8_t { Start, AwaitCall, AwaitView, Ready, Failed };
    Phase phase_{Phase::Start};
    Overlay::Vector3 target_{};
    std::chrono::steady_clock::time_point deadline_{};
};

}
