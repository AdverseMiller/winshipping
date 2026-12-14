#include "platform/ps4/game/LatestFrameMailbox.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <cassert>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

namespace {

std::vector<std::uint8_t> frame(std::uint64_t sequence, OverlayViewport viewport, bool empty = false) {
    WinshippingPs4RasterHeader header{};
    header.sequence = sequence;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = static_cast<std::uint16_t>(viewport.width);
    header.viewportHeight = static_cast<std::uint16_t>(viewport.height);
    header.contentWidth = empty ? 0 : 2;
    header.contentHeight = empty ? 0 : 2;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = empty ? 0 : 8;
    header.pixelBytes = empty ? 0 : 16;
    header.totalBytes = sizeof(header) + header.pixelBytes;
    std::vector<std::uint8_t> bytes(header.totalBytes, 0xA5);
    std::memcpy(bytes.data(), &header, sizeof(header));
    assert(winshipping_ps4_validate_raster_frame(bytes.data(), bytes.size(), 0, nullptr) == WINSHIPPING_PS4_RASTER_NONE);
    return bytes;
}

}

int main() {
    Winshipping::Ps4::Game::LatestFrameMailbox mailbox;
    const auto sink = mailbox.callbacks();
    const OverlayViewport viewport{1920, 1080};
    assert(!sink.open(sink.context, {0, 1080}));
    assert(sink.open(sink.context, viewport));
    assert(!sink.open(sink.context, viewport));
    const auto first = frame(1, viewport);
    const auto second = frame(2, viewport);
    assert(sink.present(sink.context, first.data(), first.size()));
    assert(sink.present(sink.context, second.data(), second.size()));
    assert(mailbox.droppedFrames() == 1);
    Winshipping::Ps4::Game::MailboxFrame outgoing;
    assert(mailbox.take(outgoing) && outgoing.bytes == second && outgoing.viewport.width == viewport.width && outgoing.viewport.height == viewport.height && outgoing.generation == 1);
    assert(!mailbox.take(outgoing));
    assert(!sink.present(sink.context, first.data(), first.size()));
    assert(!sink.present(sink.context, second.data(), second.size()));
    assert(mailbox.generation() == 2);
    assert(sink.open(sink.context, viewport));
    const auto clear = frame(1, viewport, true);
    assert(sink.present(sink.context, clear.data(), clear.size()));
    sink.close(sink.context);
    assert(mailbox.take(outgoing) && outgoing.bytes == clear && outgoing.generation == 3);
    assert(!mailbox.take(outgoing));
    assert(!sink.present(sink.context, clear.data(), clear.size()));
    assert(sink.open(sink.context, viewport));
    assert(sink.present(sink.context, first.data(), first.size()));
    const auto wrongViewport = frame(2, {1280, 720});
    assert(!sink.present(sink.context, wrongViewport.data(), wrongViewport.size()));
    assert(!sink.present(sink.context, second.data(), second.size()));
    assert(!mailbox.take(outgoing) && mailbox.generation() == 5);
    mailbox.reset();
    assert(mailbox.droppedFrames() == 0);
    assert(!mailbox.take(outgoing));
    assert(sink.open(sink.context, viewport));
    assert(sink.present(sink.context, first.data(), first.size()));
    assert(mailbox.take(outgoing) && outgoing.generation == 6);

    mailbox.reset();
    assert(sink.open(sink.context, viewport));
    assert(sink.present(sink.context, first.data(), first.size()));
    std::atomic<bool> senderHolding{false};
    std::atomic<bool> releaseSender{false};
    Winshipping::Ps4::Game::MailboxFrame held;
    std::thread blockedSender([&] {
        assert(mailbox.take(held));
        senderHolding.store(true);
        while (!releaseSender.load()) std::this_thread::yield();
    });
    while (!senderHolding.load()) std::this_thread::yield();
    for (std::uint64_t sequence = 2; sequence <= 64; ++sequence) {
        const auto next = frame(sequence, viewport);
        assert(sink.present(sink.context, next.data(), next.size()));
    }
    assert(mailbox.droppedFrames() == 62);
    releaseSender.store(true);
    blockedSender.join();
    assert(held.bytes == first);
    assert(mailbox.take(outgoing) && outgoing.bytes == frame(64, viewport));
    assert(!mailbox.take(outgoing));
}
