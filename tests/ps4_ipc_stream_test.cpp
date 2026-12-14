#include "platform/ps4/ipc/Stream.hpp"
#include "platform/ps4/transport/RasterFrame.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

struct Pipe {
    std::vector<std::uint8_t> bytes;
    std::size_t offset{};
    std::size_t chunk{7};
    bool fail{};
};

std::int32_t writeSome(void* context, const void* bytes, std::size_t count) {
    auto& pipe = *static_cast<Pipe*>(context);
    if (pipe.fail) return -1;
    const std::size_t accepted = std::min(count, pipe.chunk);
    const auto* source = static_cast<const std::uint8_t*>(bytes);
    pipe.bytes.insert(pipe.bytes.end(), source, source + accepted);
    return static_cast<std::int32_t>(accepted);
}

std::int32_t readSome(void* context, void* bytes, std::size_t count) {
    auto& pipe = *static_cast<Pipe*>(context);
    if (pipe.fail) return -1;
    const std::size_t accepted = std::min({count, pipe.chunk, pipe.bytes.size() - pipe.offset});
    if (accepted == 0) return 0;
    std::memcpy(bytes, pipe.bytes.data() + pipe.offset, accepted);
    pipe.offset += accepted;
    return static_cast<std::int32_t>(accepted);
}

}

int main() {
    std::vector<std::uint8_t> frame;
    assert(Winshipping::Ps4::Transport::buildRasterFrame(frame, 7, {64, 32}, {}, nullptr, nullptr));
    Pipe pipe;
    assert(Winshipping::Ps4::Ipc::writeFrame(writeSome, &pipe, frame) == Winshipping::Ps4::Ipc::StreamResult::Ok);
    assert(pipe.bytes == frame);
    Pipe pointerPipe;
    assert(Winshipping::Ps4::Ipc::writeFrame(writeSome, &pointerPipe, frame.data(), frame.size()) == Winshipping::Ps4::Ipc::StreamResult::Ok && pointerPipe.bytes == frame);
    const auto pointerBytes = pointerPipe.bytes.size();
    assert(Winshipping::Ps4::Ipc::writeFrame(writeSome, &pointerPipe, nullptr, frame.size()) == Winshipping::Ps4::Ipc::StreamResult::Frame && pointerPipe.bytes.size() == pointerBytes);
    assert(Winshipping::Ps4::Ipc::writeFrame(writeSome, &pointerPipe, frame.data(), frame.size() - 1) == Winshipping::Ps4::Ipc::StreamResult::Frame && pointerPipe.bytes.size() == pointerBytes);
    assert(Winshipping::Ps4::Ipc::writeFrame(nullptr, &pointerPipe, frame.data(), frame.size()) == Winshipping::Ps4::Ipc::StreamResult::Io);
    std::vector<std::uint8_t> received;
    assert(Winshipping::Ps4::Ipc::readFrame(readSome, &pipe, 6, received) == Winshipping::Ps4::Ipc::StreamResult::Ok && received == frame);
    pipe.offset = 0;
    received.assign(1, 0xA5);
    assert(Winshipping::Ps4::Ipc::readFrame(readSome, &pipe, 7, received) == Winshipping::Ps4::Ipc::StreamResult::Frame && received == std::vector<std::uint8_t>(1, 0xA5));
    pipe.bytes.resize(sizeof(WinshippingPs4RasterHeader) - 1);
    pipe.offset = 0;
    assert(Winshipping::Ps4::Ipc::readFrame(readSome, &pipe, 0, received) == Winshipping::Ps4::Ipc::StreamResult::Io && received == std::vector<std::uint8_t>(1, 0xA5));
    pipe.bytes = frame;
    pipe.offset = 0;
    std::uint32_t huge = WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES + sizeof(WinshippingPs4RasterHeader) + 1;
    std::memcpy(pipe.bytes.data() + offsetof(WinshippingPs4RasterHeader, totalBytes), &huge, sizeof(huge));
    assert(Winshipping::Ps4::Ipc::readFrame(readSome, &pipe, 0, received) == Winshipping::Ps4::Ipc::StreamResult::Length && pipe.offset == sizeof(WinshippingPs4RasterHeader));
    pipe.fail = true;
    assert(Winshipping::Ps4::Ipc::writeFrame(writeSome, &pipe, frame) == Winshipping::Ps4::Ipc::StreamResult::Io);
    assert(Winshipping::Ps4::Ipc::readFrame(readSome, &pipe, 0, received) == Winshipping::Ps4::Ipc::StreamResult::Io);
    frame[0] = 0;
    assert(Winshipping::Ps4::Ipc::writeFrame(writeSome, &pipe, frame) == Winshipping::Ps4::Ipc::StreamResult::Frame);

    WinshippingPs4RasterHeader largeHeader{};
    largeHeader.sequence = 8;
    largeHeader.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    largeHeader.version = WINSHIPPING_PS4_RASTER_VERSION;
    largeHeader.headerBytes = sizeof(largeHeader);
    largeHeader.viewportWidth = 64;
    largeHeader.viewportHeight = 32;
    largeHeader.contentWidth = 64;
    largeHeader.contentHeight = 32;
    largeHeader.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    largeHeader.strideBytes = 64 * 4;
    largeHeader.pixelBytes = 64 * 32 * 4;
    largeHeader.totalBytes = sizeof(largeHeader) + largeHeader.pixelBytes;
    std::vector<std::uint8_t> largeFrame(largeHeader.totalBytes);
    std::memcpy(largeFrame.data(), &largeHeader, sizeof(largeHeader));
    Pipe slowWriter;
    slowWriter.chunk = 1;
    assert(Winshipping::Ps4::Ipc::writeFrame(writeSome, &slowWriter, largeFrame) == Winshipping::Ps4::Ipc::StreamResult::Io);
    assert(slowWriter.bytes.size() == 1024);
    Pipe slowReader;
    slowReader.bytes = largeFrame;
    slowReader.chunk = 1;
    assert(Winshipping::Ps4::Ipc::readFrame(readSome, &slowReader, 0, received) == Winshipping::Ps4::Ipc::StreamResult::Io);
    assert(slowReader.offset == 1024 && received == std::vector<std::uint8_t>(1, 0xA5));
}
