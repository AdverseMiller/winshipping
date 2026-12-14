#pragma once

#include "platform/OverlayBackend.hpp"
#include "platform/ps4/ActorProbe.hpp"
#include "platform/ps4/CameraProbe.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Winshipping::Ps4 {

struct ActorPreviewMarker {
    std::uint64_t actor{};
    ActorKind kind{};
    std::string className;
    int x{};
    int y{};
    double distanceMeters{};
};

struct ActorPreviewResult {
    std::vector<ActorPreviewMarker> markers;
    std::size_t staleSkipped{};
    std::size_t stateSkipped{};
    std::size_t attachedSkipped{};
    std::size_t positionSkipped{};
    std::size_t projectionSkipped{};
    std::size_t offscreenSkipped{};
};

ActorPreviewResult projectActorPreview(ProcessMemory& memory, const ActorProbeResult& actors, const CameraSnapshot& camera, OverlayViewport viewport);

}
