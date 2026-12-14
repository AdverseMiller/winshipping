#include "platform/ps4/game/LatestFrameMailbox.hpp"

#include "platform/ps4/game/RuntimePresenterRegistration.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <limits>

namespace Winshipping::Ps4::Game {

RuntimeFrameSink LatestFrameMailbox::callbacks() { return {this, openCallback, presentCallback, closeCallback}; }

void LatestFrameMailbox::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    pendingValid_ = false;
    open_ = false;
    viewport_ = {};
    lastSequence_ = 0;
    droppedFrames_ = 0;
}

bool LatestFrameMailbox::open(OverlayViewport viewport) {
    if (!validRuntimeViewport(viewport)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (open_ || generation_ == std::numeric_limits<std::uint64_t>::max()) return false;
    ++generation_;
    viewport_ = viewport;
    lastSequence_ = 0;
    pendingValid_ = false;
    open_ = true;
    return true;
}

bool LatestFrameMailbox::present(const std::uint8_t* bytes, std::size_t length) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!open_) return false;
    WinshippingPs4RasterHeader header{};
    if (winshipping_ps4_validate_raster_frame(bytes, length, lastSequence_, &header) != WINSHIPPING_PS4_RASTER_NONE || header.viewportWidth != viewport_.width || header.viewportHeight != viewport_.height) {
        open_ = false;
        pendingValid_ = false;
        if (generation_ < std::numeric_limits<std::uint64_t>::max()) ++generation_;
        return false;
    }
    if (pendingValid_) ++droppedFrames_;
    pending_.assign(bytes, bytes + length);
    pendingValid_ = true;
    lastSequence_ = header.sequence;
    return true;
}

void LatestFrameMailbox::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    open_ = false;
}

bool LatestFrameMailbox::take(MailboxFrame& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!pendingValid_) return false;
    frame.bytes.swap(pending_);
    frame.viewport = viewport_;
    frame.generation = generation_;
    pendingValid_ = false;
    return true;
}

std::uint64_t LatestFrameMailbox::generation() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return generation_;
}

std::uint64_t LatestFrameMailbox::droppedFrames() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return droppedFrames_;
}

bool LatestFrameMailbox::openCallback(void* context, OverlayViewport viewport) { return static_cast<LatestFrameMailbox*>(context)->open(viewport); }

bool LatestFrameMailbox::presentCallback(void* context, const std::uint8_t* bytes, std::size_t length) { return static_cast<LatestFrameMailbox*>(context)->present(bytes, length); }

void LatestFrameMailbox::closeCallback(void* context) { static_cast<LatestFrameMailbox*>(context)->close(); }

}
