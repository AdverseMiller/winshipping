#pragma once

#include "platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp"
#include "platform/ps4/display/ingame/VideoOutSurfaceVerifier.hpp"

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct VideoOutRegisterCall {
    std::int32_t result{};
    std::int32_t handle{};
    std::int32_t startIndex{};
    std::int32_t count{};
    const void* addresses{};
    const void* attributes{};
    GpuMode gpuMode{GpuMode::Unknown};
    // Zero keeps the standalone observer behavior. Native callbacks use a
    // token from beginRegister to reject stale post-call observations.
    std::uint32_t expectedMutationEpoch{};
};

struct VideoOutRegistrationReadOps {
    void* context{};
    bool (*copy)(void*, const void*, void*, std::size_t){};
};

// Called only after the original RegisterBuffers call returns. The caller retains the original arguments until this returns.
// A failed or unverifiable registration invalidates any prior snapshot for the handle.
bool observeVideoOutRegister(VideoOutRegistrationTracker& tracker, const VideoOutRegisterCall& call, VideoOutRegistrationReadOps reads, VideoOutSurfaceProtectionOps protection);

VideoOutRegistrationReadOps makeNativeVideoOutRegistrationReadOps();

}
