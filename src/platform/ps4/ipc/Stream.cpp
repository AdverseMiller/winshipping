#include "platform/ps4/ipc/Stream.hpp"

#include "platform/ps4/transport/RasterWire.h"

#include <algorithm>
#include <chrono>
#include <cstring>

namespace Winshipping::Ps4::Ipc {
namespace {

constexpr std::size_t MaximumTransfer = 65536;
constexpr std::size_t MaximumCallbacksPerFrame = 1024;
constexpr auto MaximumFrameTime = std::chrono::seconds(2);

struct TransferBudget {
    std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() + MaximumFrameTime};
    std::size_t callbacks{};

    bool consume() { return callbacks++ < MaximumCallbacksPerFrame && std::chrono::steady_clock::now() < deadline; }
};

bool validHeaderBeforeAllocation(const WinshippingPs4RasterHeader& header, std::uint64_t lastSequence) {
    if (header.magic != WINSHIPPING_PS4_RASTER_MAGIC || header.version != WINSHIPPING_PS4_RASTER_VERSION || header.headerBytes != sizeof(header) || header.pixelFormat != WINSHIPPING_PS4_RASTER_FORMAT_RGBA8 || header.reserved != 0 || header.sequence <= lastSequence || header.sequence == 0) return false;
    if (header.viewportWidth == 0 || header.viewportHeight == 0 || header.viewportWidth > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || header.viewportHeight > WINSHIPPING_PS4_RASTER_MAX_DIMENSION || static_cast<std::uint64_t>(header.viewportWidth) * header.viewportHeight * 4 > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return false;
    if (header.contentWidth == 0 || header.contentHeight == 0) return header.contentX == 0 && header.contentY == 0 && header.contentWidth == 0 && header.contentHeight == 0 && header.strideBytes == 0 && header.pixelBytes == 0 && header.totalBytes == sizeof(header);
    if (header.contentX >= header.viewportWidth || header.contentY >= header.viewportHeight || header.contentWidth > header.viewportWidth - header.contentX || header.contentHeight > header.viewportHeight - header.contentY || header.strideBytes != static_cast<std::uint32_t>(header.contentWidth) * 4 || header.pixelBytes != static_cast<std::uint64_t>(header.strideBytes) * header.contentHeight || header.pixelBytes > WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return false;
    return header.totalBytes == sizeof(header) + header.pixelBytes;
}

bool writeExact(WriteSome write, void* context, const std::uint8_t* bytes, std::size_t length, TransferBudget& budget) {
    std::size_t transferred{};
    while (transferred < length) {
        if (!budget.consume()) return false;
        const std::size_t requested = std::min(length - transferred, MaximumTransfer);
        const std::int32_t count = write(context, bytes + transferred, requested);
        if (count <= 0 || static_cast<std::size_t>(count) > requested) return false;
        transferred += static_cast<std::size_t>(count);
    }
    return true;
}

bool readExact(ReadSome read, void* context, std::uint8_t* bytes, std::size_t length, TransferBudget& budget) {
    std::size_t transferred{};
    while (transferred < length) {
        if (!budget.consume()) return false;
        const std::size_t requested = std::min(length - transferred, MaximumTransfer);
        const std::int32_t count = read(context, bytes + transferred, requested);
        if (count <= 0 || static_cast<std::size_t>(count) > requested) return false;
        transferred += static_cast<std::size_t>(count);
    }
    return true;
}

}

StreamResult writeFrame(WriteSome write, void* context, const std::vector<std::uint8_t>& frame) {
    return writeFrame(write, context, frame.data(), frame.size());
}

StreamResult writeFrame(WriteSome write, void* context, const std::uint8_t* bytes, std::size_t length) {
    if (!write) return StreamResult::Io;
    if (winshipping_ps4_validate_raster_frame(bytes, length, 0, nullptr) != WINSHIPPING_PS4_RASTER_NONE) return StreamResult::Frame;
    TransferBudget budget;
    return writeExact(write, context, bytes, length, budget) ? StreamResult::Ok : StreamResult::Io;
}

StreamResult readFrame(ReadSome read, void* context, std::uint64_t lastSequence, std::vector<std::uint8_t>& output) {
    if (!read) return StreamResult::Io;
    TransferBudget budget;
    WinshippingPs4RasterHeader header{};
    if (!readExact(read, context, reinterpret_cast<std::uint8_t*>(&header), sizeof(header), budget)) return StreamResult::Io;
    if (header.totalBytes < sizeof(header) || header.totalBytes > sizeof(header) + WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES) return StreamResult::Length;
    if (!validHeaderBeforeAllocation(header, lastSequence)) return StreamResult::Frame;
    std::vector<std::uint8_t> frame(header.totalBytes);
    std::memcpy(frame.data(), &header, sizeof(header));
    if (!readExact(read, context, frame.data() + sizeof(header), frame.size() - sizeof(header), budget)) return StreamResult::Io;
    if (winshipping_ps4_validate_raster_frame(frame.data(), frame.size(), lastSequence, nullptr) != WINSHIPPING_PS4_RASTER_NONE) return StreamResult::Frame;
    output.swap(frame);
    return StreamResult::Ok;
}

}
