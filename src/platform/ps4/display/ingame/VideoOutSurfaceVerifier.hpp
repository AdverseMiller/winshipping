#pragma once

#include "platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct VideoOutSurfaceProtectionOps {
    void* context{};
    std::int32_t (*query)(void*, void*, void**, void**, std::int32_t*){};
};

// Verifies the required registered surface span only. The result does not grant ownership of the surrounding mapping.
// Protection can change after this call; a submit path must revalidate its own lifetime and registration conditions.
bool verifyVideoOutSurface(const VideoOutSurfaceProtectionOps& ops, std::uint64_t address, const VideoOutBufferAttributes& attributes, VerifiedVideoOutBuffer& output);

VideoOutSurfaceProtectionOps makeNativeVideoOutSurfaceProtectionOps();

}
