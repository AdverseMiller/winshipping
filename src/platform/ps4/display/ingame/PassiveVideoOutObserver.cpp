#include "platform/ps4/display/ingame/PassiveVideoOutObserver.hpp"

namespace Winshipping::Ps4::Ingame {

PassiveVideoOutObservation observePassiveVideoOutRegister(VideoOutRegistrationTracker& tracker, const PassiveVideoOutRegisterArgs& args, PassiveVideoOutRegisterOriginal original, VideoOutRegistrationReadOps reads, VideoOutSurfaceProtectionOps protection) {
    if (!original.call) return {};
    const std::int32_t result = original.call(original.context, args);
    const VideoOutRegisterCall observed{result, args.handle, args.startIndex, args.count, args.addresses, args.attributes, args.gpuMode, args.expectedMutationEpoch};
    return {result, true, observeVideoOutRegister(tracker, observed, reads, protection)};
}

PassiveVideoOutObservation observePassiveVideoOutUnregister(VideoOutRegistrationTracker& tracker, const PassiveVideoOutUnregisterArgs& args, PassiveVideoOutUnregisterOriginal original) {
    if (!original.call) return {};
    const std::int32_t result = original.call(original.context, args);
    tracker.observeUnregister(result, args.handle, args.group);
    return {result, true, false};
}

PassiveVideoOutObservation observePassiveVideoOutClose(VideoOutRegistrationTracker& tracker, const PassiveVideoOutCloseArgs& args, PassiveVideoOutCloseOriginal original) {
    if (!original.call) return {};
    const std::int32_t result = original.call(original.context, args);
    tracker.observeClose(result, args.handle);
    return {result, true, false};
}

}
