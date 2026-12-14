#pragma once

#include "platform/ps4/display/ingame/VideoOutRegistrationAdapter.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct PassiveVideoOutRegisterArgs {
    std::int32_t handle{};
    std::int32_t startIndex{};
    const void* addresses{};
    std::int32_t count{};
    const void* attributes{};
    GpuMode gpuMode{GpuMode::Unknown};
    std::uint32_t expectedMutationEpoch{};
};

struct PassiveVideoOutUnregisterArgs { std::int32_t handle{}; std::int32_t group{}; };
struct PassiveVideoOutCloseArgs { std::int32_t handle{}; };
struct PassiveVideoOutRegisterOriginal { void* context{}; std::int32_t (*call)(void*, const PassiveVideoOutRegisterArgs&){}; };
struct PassiveVideoOutUnregisterOriginal { void* context{}; std::int32_t (*call)(void*, const PassiveVideoOutUnregisterArgs&){}; };
struct PassiveVideoOutCloseOriginal { void* context{}; std::int32_t (*call)(void*, const PassiveVideoOutCloseArgs&){}; };
struct PassiveVideoOutObservation { std::int32_t originalResult{-1}; bool originalCalled{}; bool registrationVerified{}; };

// Each observer invokes its original exactly once with unchanged arguments, then
// records only successfully verified state. No hook or VideoOut write is performed.
PassiveVideoOutObservation observePassiveVideoOutRegister(VideoOutRegistrationTracker& tracker, const PassiveVideoOutRegisterArgs& args, PassiveVideoOutRegisterOriginal original, VideoOutRegistrationReadOps reads, VideoOutSurfaceProtectionOps protection);
PassiveVideoOutObservation observePassiveVideoOutUnregister(VideoOutRegistrationTracker& tracker, const PassiveVideoOutUnregisterArgs& args, PassiveVideoOutUnregisterOriginal original);
PassiveVideoOutObservation observePassiveVideoOutClose(VideoOutRegistrationTracker& tracker, const PassiveVideoOutCloseArgs& args, PassiveVideoOutCloseOriginal original);

}
