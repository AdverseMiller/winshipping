#include "platform/ps4/game/RuntimeDisplayGate.hpp"
#include "platform/ps4/game/RuntimePresenterRegistration.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace {

bool openFrame(void*, OverlayViewport) { return true; }
bool presentFrame(void*, const std::uint8_t*, std::size_t) { return true; }
void closeFrame(void*) {}

}

int main() {
    using Winshipping::Ps4::Game::NativeIngameConsumerStatus;
    using Winshipping::Ps4::Game::RuntimePresenterRegistration;
    using Winshipping::Ps4::Game::runtimeDisplayReady;
    using Winshipping::Ps4::Game::runtimeInitialDisplayReady;

    RuntimePresenterRegistration registration;
    assert(!runtimeDisplayReady(registration.ready(), false, {}));
    assert(registration.configure({nullptr, openFrame, presentFrame, closeFrame}, {1920u, 1080u}, false));
    assert(registration.ready());
    assert(runtimeDisplayReady(registration.ready(), false, {}));
    assert(!runtimeDisplayReady(registration.ready(), true, {}));
    NativeIngameConsumerStatus consumer{true, true, true, true};
    assert(runtimeDisplayReady(registration.ready(), true, consumer));
    consumer.coherentCompletionAvailable = false;
    assert(!runtimeDisplayReady(registration.ready(), true, consumer));
    assert(!runtimeInitialDisplayReady(registration.ready(), true, consumer));
    consumer.initialSubmissionReady = true;
    assert(runtimeInitialDisplayReady(registration.ready(), true, consumer));
    assert(!runtimeDisplayReady(registration.ready(), true, consumer));
    consumer.surfaceRegistered = false;
    assert(!runtimeInitialDisplayReady(registration.ready(), true, consumer));
    consumer = {true, true, true, true};
    consumer.surfaceRegistered = false;
    assert(!runtimeDisplayReady(registration.ready(), true, consumer));
    consumer = {true, true, true, true};
    consumer.submitCallbackInstalled = false;
    assert(!runtimeDisplayReady(registration.ready(), true, consumer));
    consumer = {true, true, true, true};
    consumer.gpuResourcesReady = false;
    assert(!runtimeDisplayReady(registration.ready(), true, consumer));
}
