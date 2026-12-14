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
    using Winshipping::Ps4::Game::RuntimeFrameSink;
    using Winshipping::Ps4::Game::RuntimePresenterRegistration;
    using Winshipping::Ps4::Game::validRuntimeViewport;

    RuntimePresenterRegistration registration;
    int firstContext{};
    int secondContext{};
    const RuntimeFrameSink first{&firstContext, openFrame, presentFrame, closeFrame};
    const RuntimeFrameSink second{&secondContext, openFrame, presentFrame, closeFrame};
    assert(!registration.ready());
    assert(validRuntimeViewport({1280, 720}));
    assert(validRuntimeViewport({1920, 1080}));
    assert(registration.configure(first, {1280, 720}, false));
    assert(registration.ready() && registration.sink().context == &firstContext && registration.viewport().width == 1280 && registration.viewport().height == 720);
    assert(!registration.configure(second, {1920, 1080}, true));
    assert(!registration.configure({}, {}, true));
    assert(registration.sink().context == &firstContext && registration.viewport().width == 1280);
    assert(!registration.configure(second, {0, 1080}, false));
    assert(!registration.configure(second, {1920, 0}, false));
    assert(!registration.configure(second, {8193, 1080}, false));
    assert(!registration.configure(second, {4096, 2160}, false));
    assert(!registration.configure({&secondContext, openFrame, nullptr, closeFrame}, {1920, 1080}, false));
    assert(!registration.configure({}, {1920, 1080}, false));
    assert(registration.sink().context == &firstContext && registration.viewport().width == 1280);
    assert(registration.configure(second, {1920, 1080}, false));
    assert(registration.ready() && registration.sink().context == &secondContext && registration.viewport().width == 1920 && registration.viewport().height == 1080);
    assert(registration.configure({}, {}, false));
    assert(!registration.ready() && registration.viewport().width == 0 && registration.viewport().height == 0);
}
