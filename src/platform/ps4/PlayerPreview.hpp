#pragma once

#include "Unreal.hpp"
#include "memory/ProcessMemory.hpp"
#include "overlay/OverlayPrimitives.hpp"
#include "platform/ps4/CameraProbe.hpp"
#include "platform/ps4/PlayerProbe.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Winshipping::Ps4 {

struct PreviewBox {
    Unreal::PlayerBox box;
    std::uint8_t team{};
    double distance{};
    double capsuleHalfHeight{};
    double capsuleRadius{};
};

struct PlayerPreviewResult {
    std::vector<PreviewBox> boxes;
    std::size_t localSkipped{};
    std::size_t staleSkipped{};
    std::size_t attachedSkipped{};
    std::size_t capsuleRejected{};
    std::size_t projectionRejected{};
    std::size_t offscreenSkipped{};
};

PlayerPreviewResult projectPlayerPreview(ProcessMemory& memory, const PlayerProbeResult& players, const CameraSnapshot& camera, OverlayViewport viewport);

}
