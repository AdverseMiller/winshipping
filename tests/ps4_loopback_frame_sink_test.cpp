#include "platform/ps4/game/LoopbackFrameSink.hpp"
#include "platform/ps4/game/RuntimePresenterRegistration.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

struct FakeSocket {
    std::vector<std::uint8_t> sent;
    std::vector<std::int32_t> closed;
    std::uint16_t port{};
    std::size_t chunk{7};
    unsigned connectCalls{};
    unsigned writeCalls{};
    unsigned failWriteCall{};
    bool failConnect{};
};

std::int32_t connectFake(void* context, std::uint16_t port) {
    auto& fake = *static_cast<FakeSocket*>(context);
    ++fake.connectCalls;
    fake.port = port;
    return fake.failConnect ? -1 : static_cast<std::int32_t>(fake.connectCalls + 10);
}

void closeFake(void* context, std::int32_t socket) { static_cast<FakeSocket*>(context)->closed.push_back(socket); }

std::int32_t writeFake(void* context, std::int32_t socket, const void* bytes, std::size_t length) {
    auto& fake = *static_cast<FakeSocket*>(context);
    ++fake.writeCalls;
    if (socket < 0 || fake.writeCalls == fake.failWriteCall) return -1;
    const std::size_t count = std::min(length, fake.chunk);
    const auto* source = static_cast<const std::uint8_t*>(bytes);
    fake.sent.insert(fake.sent.end(), source, source + count);
    return static_cast<std::int32_t>(count);
}

std::vector<std::uint8_t> frame(std::uint64_t sequence, OverlayViewport viewport) {
    WinshippingPs4RasterHeader header{};
    header.sequence = sequence;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = static_cast<std::uint16_t>(viewport.width);
    header.viewportHeight = static_cast<std::uint16_t>(viewport.height);
    header.contentWidth = 2;
    header.contentHeight = 2;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = 8;
    header.pixelBytes = 16;
    header.totalBytes = sizeof(header) + header.pixelBytes;
    std::vector<std::uint8_t> bytes(header.totalBytes, 0xA5);
    std::memcpy(bytes.data(), &header, sizeof(header));
    assert(winshipping_ps4_validate_raster_frame(bytes.data(), bytes.size(), 0, nullptr) == WINSHIPPING_PS4_RASTER_NONE);
    return bytes;
}

}

int main() {
    FakeSocket fake;
    Winshipping::Ps4::Game::LoopbackFrameSink sink({&fake, connectFake, closeFake, writeFake});
    const auto callbacks = sink.callbacks();
    Winshipping::Ps4::Game::RuntimePresenterRegistration registration;
    assert(registration.configure(callbacks, {1280, 720}, false));
    assert(!registration.configure(callbacks, {0, 720}, false));
    assert(!registration.configure(callbacks, {1920, 1080}, true));
    assert(registration.viewport().width == 1280 && registration.viewport().height == 720);
    assert(!callbacks.open(callbacks.context, {0, 720}) && fake.connectCalls == 0);
    assert(!callbacks.open(callbacks.context, {8192, 1025}) && fake.connectCalls == 0);
    assert(callbacks.open(callbacks.context, {1280, 720}) && fake.connectCalls == 1 && fake.port == Winshipping::Ps4::Ipc::OverlayPort && sink.connected());
    assert(!callbacks.open(callbacks.context, {1280, 720}) && fake.connectCalls == 1);
    const auto first = frame(1, {1280, 720});
    const auto second = frame(2, {1280, 720});
    assert(callbacks.present(callbacks.context, first.data(), first.size()));
    assert(callbacks.present(callbacks.context, second.data(), second.size()));
    std::vector<std::uint8_t> expected = first;
    expected.insert(expected.end(), second.begin(), second.end());
    assert(fake.sent == expected && fake.writeCalls > 2);
    assert(!callbacks.present(callbacks.context, first.data(), first.size()) && !sink.connected() && fake.closed.size() == 1 && fake.closed.front() == 11);
    callbacks.close(callbacks.context);
    assert(fake.closed.size() == 1);

    assert(registration.configure(callbacks, {1920, 1080}, false));
    assert(callbacks.open(callbacks.context, {1920, 1080}) && fake.connectCalls == 2);
    const auto sentBeforeMismatch = fake.sent.size();
    assert(!callbacks.present(callbacks.context, first.data(), first.size()) && fake.sent.size() == sentBeforeMismatch && fake.closed.size() == 2 && fake.closed.back() == 12);

    assert(callbacks.open(callbacks.context, {1920, 1080}));
    const auto fullHd = frame(1, {1920, 1080});
    fake.failWriteCall = fake.writeCalls + 2;
    assert(!callbacks.present(callbacks.context, fullHd.data(), fullHd.size()) && !sink.connected() && fake.closed.size() == 3 && fake.closed.back() == 13);
    fake.failWriteCall = 0;
    fake.failConnect = true;
    assert(!callbacks.open(callbacks.context, {1920, 1080}) && fake.connectCalls == 4 && fake.closed.size() == 3);
}
