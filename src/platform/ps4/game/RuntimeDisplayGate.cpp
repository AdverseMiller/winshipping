#include "platform/ps4/game/RuntimeDisplayGate.hpp"

namespace Winshipping::Ps4::Game {

bool runtimeDisplayReady(bool frameSinkReady, bool ingameConfigured, NativeIngameConsumerStatus consumer) {
    if (!frameSinkReady) return false;
    if (!ingameConfigured) return true;
    return consumer.submitCallbackInstalled && consumer.surfaceRegistered && consumer.gpuResourcesReady && consumer.coherentCompletionAvailable;
}

bool runtimeInitialDisplayReady(bool frameSinkReady, bool ingameConfigured, NativeIngameConsumerStatus consumer) {
    return frameSinkReady && ingameConfigured && consumer.submitCallbackInstalled && consumer.surfaceRegistered && consumer.gpuResourcesReady && consumer.initialSubmissionReady;
}

}
