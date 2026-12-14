#include "platform/ps4/game/LoopbackFrameSink.hpp"

#include "platform/ps4/game/RuntimePresenterRegistration.hpp"
#include "platform/ps4/ipc/Stream.hpp"
#include "platform/ps4/transport/RasterWire.h"

namespace Winshipping::Ps4::Game {

LoopbackFrameSink::~LoopbackFrameSink() { close(); }

RuntimeFrameSink LoopbackFrameSink::callbacks() { return {this, openCallback, presentCallback, closeCallback}; }

bool LoopbackFrameSink::open(OverlayViewport viewport) {
    if (connected() || !ops_.connect || !ops_.close || !ops_.writeSome || !port_ || !validRuntimeViewport(viewport)) return false;
    const std::int32_t socket = ops_.connect(ops_.context, port_);
    if (socket < 0) return false;
    socket_ = socket;
    viewport_ = viewport;
    lastSequence_ = 0;
    return true;
}

bool LoopbackFrameSink::present(const std::uint8_t* bytes, std::size_t length) {
    if (!connected()) return false;
    WinshippingPs4RasterHeader header{};
    if (winshipping_ps4_validate_raster_frame(bytes, length, lastSequence_, &header) != WINSHIPPING_PS4_RASTER_NONE || header.viewportWidth != viewport_.width || header.viewportHeight != viewport_.height || Ipc::writeFrame(writeCallback, this, bytes, length) != Ipc::StreamResult::Ok) { close(); return false; }
    lastSequence_ = header.sequence;
    return true;
}

void LoopbackFrameSink::close() {
    if (connected() && ops_.close) ops_.close(ops_.context, socket_);
    socket_ = -1;
    viewport_ = {};
    lastSequence_ = 0;
}

bool LoopbackFrameSink::openCallback(void* context, OverlayViewport viewport) { return static_cast<LoopbackFrameSink*>(context)->open(viewport); }

bool LoopbackFrameSink::presentCallback(void* context, const std::uint8_t* bytes, std::size_t length) { return static_cast<LoopbackFrameSink*>(context)->present(bytes, length); }

void LoopbackFrameSink::closeCallback(void* context) { static_cast<LoopbackFrameSink*>(context)->close(); }

std::int32_t LoopbackFrameSink::writeCallback(void* context, const void* bytes, std::size_t length) {
    auto& sink = *static_cast<LoopbackFrameSink*>(context);
    return sink.ops_.writeSome(sink.ops_.context, sink.socket_, bytes, length);
}

}
