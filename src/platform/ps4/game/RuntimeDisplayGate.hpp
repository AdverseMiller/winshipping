#pragma once

namespace Winshipping::Ps4::Game {

struct NativeIngameConsumerStatus {
    bool submitCallbackInstalled{};
    bool surfaceRegistered{};
    bool gpuResourcesReady{};
    bool coherentCompletionAvailable{};
    bool initialSubmissionReady{};
};

// A frame mailbox and CPU presenter do not prove that a native display path consumes frames.
bool runtimeDisplayReady(bool frameSinkReady, bool ingameConfigured, NativeIngameConsumerStatus consumer);
// Production startup may send a fresh first frame before any completion can be observed.
bool runtimeInitialDisplayReady(bool frameSinkReady, bool ingameConfigured, NativeIngameConsumerStatus consumer);

}
