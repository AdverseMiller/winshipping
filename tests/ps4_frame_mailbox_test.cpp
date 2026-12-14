#include "platform/ps4/display/ingame/FrameMailbox.hpp"
#include "platform/ps4/game/FrameMailboxSink.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

std::vector<std::uint8_t> frame(std::uint64_t sequence, std::uint16_t width, std::uint16_t height, std::uint8_t red, bool clear = false) {
    WinshippingPs4RasterHeader header{};
    header.sequence = sequence;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = width;
    header.viewportHeight = height;
    header.contentWidth = clear ? 0 : 1;
    header.contentHeight = clear ? 0 : 1;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = clear ? 0 : 4;
    header.pixelBytes = clear ? 0 : 4;
    header.totalBytes = sizeof(header) + header.pixelBytes;
    std::vector<std::uint8_t> result(header.totalBytes);
    std::memcpy(result.data(), &header, sizeof(header));
    if (!clear) result[sizeof(header)] = red;
    return result;
}

}

int main() {
    Winshipping::Ps4::Ingame::FrameMailbox mailbox;
    Winshipping::Ps4::Ingame::FrameSnapshot snapshot;
    assert(!mailbox.open({0, 1080}));
    assert(mailbox.open({1920, 1080}));
    assert(!mailbox.open({1920, 1080}));
    assert(mailbox.trySnapshot(snapshot) && snapshot.active && !snapshot.frame && snapshot.generation == 1);

    const auto first = frame(1, 1920, 1080, 11);
    assert(mailbox.publish(first.data(), first.size()));
    assert(mailbox.trySnapshot(snapshot) && snapshot.frame && snapshot.frame->at(sizeof(WinshippingPs4RasterHeader)) == 11);
    const auto previous = snapshot.frame;
    const auto previousRevision = snapshot.revision;
    assert(!mailbox.publish(first.data(), first.size()));
    const auto wrongViewport = frame(2, 1280, 720, 22);
    assert(!mailbox.publish(wrongViewport.data(), wrongViewport.size()));
    const auto second = frame(2, 1920, 1080, 33);
    assert(mailbox.publish(second.data(), second.size()));
    assert(mailbox.trySnapshot(snapshot) && snapshot.revision > previousRevision && snapshot.frame->at(sizeof(WinshippingPs4RasterHeader)) == 33);
    assert(previous->at(sizeof(WinshippingPs4RasterHeader)) == 11);
    const auto acceptedRevision = snapshot.revision;
    auto malformed = frame(3, 1920, 1080, 44);
    malformed[offsetof(WinshippingPs4RasterHeader, magic)] ^= 1;
    assert(!mailbox.publish(malformed.data(), malformed.size()));
    assert(mailbox.trySnapshot(snapshot) && snapshot.revision == acceptedRevision && snapshot.frame->at(sizeof(WinshippingPs4RasterHeader)) == 33);

    const auto blank = frame(3, 1920, 1080, 0, true);
    assert(mailbox.publish(blank.data(), blank.size()));
    assert(mailbox.trySnapshot(snapshot) && snapshot.frame && snapshot.frame->size() == sizeof(WinshippingPs4RasterHeader));
    mailbox.close();
    assert(mailbox.trySnapshot(snapshot) && !snapshot.active && !snapshot.frame && !snapshot.viewport);
    assert(!mailbox.publish(second.data(), second.size()));
    assert(mailbox.open({1920, 1080}));
    assert(mailbox.publish(first.data(), first.size()));
    assert(mailbox.trySnapshot(snapshot) && snapshot.active && snapshot.generation == 3 && snapshot.frame->at(sizeof(WinshippingPs4RasterHeader)) == 11);

    mailbox.close();
    const auto sink = Winshipping::Ps4::Game::makeFrameMailboxSink(mailbox);
    assert(sink.context == &mailbox && sink.open(sink.context, {1920, 1080}));
    assert(sink.present(sink.context, first.data(), first.size()));
    assert(mailbox.trySnapshot(snapshot) && snapshot.active && snapshot.frame->at(sizeof(WinshippingPs4RasterHeader)) == 11);
    sink.close(sink.context);
    assert(mailbox.trySnapshot(snapshot) && !snapshot.active && !snapshot.frame);
}
