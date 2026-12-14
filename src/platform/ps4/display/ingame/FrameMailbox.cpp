#include "platform/ps4/display/ingame/FrameMailbox.hpp"

#include "platform/ps4/transport/RasterWire.h"

#include <new>

namespace Winshipping::Ps4::Ingame {
namespace {

bool validViewport(OverlayViewport viewport) {
    return viewport && viewport.width <= WINSHIPPING_PS4_RASTER_MAX_DIMENSION && viewport.height <= WINSHIPPING_PS4_RASTER_MAX_DIMENSION && static_cast<std::uint64_t>(viewport.width) * viewport.height * 4u <= WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES;
}

}

bool FrameMailbox::open(OverlayViewport viewport) {
    if (!validViewport(viewport)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (latest_.active || generation_ == UINT64_MAX || revision_ == UINT64_MAX) return false;
    lastWireSequence_ = 0;
    latest_ = {{}, viewport, ++generation_, ++revision_, true};
    return true;
}

bool FrameMailbox::publish(const std::uint8_t* bytes, std::size_t length) {
    WinshippingPs4RasterHeader header{};
    if (winshipping_ps4_validate_raster_frame(bytes, length, 0, &header) != WINSHIPPING_PS4_RASTER_NONE) return false;
    std::uint64_t generation = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!latest_.active || header.viewportWidth != latest_.viewport.width || header.viewportHeight != latest_.viewport.height || header.sequence <= lastWireSequence_ || revision_ == UINT64_MAX) return false;
        generation = latest_.generation;
    }
    std::shared_ptr<const std::vector<std::uint8_t>> frame;
    try { frame = std::make_shared<const std::vector<std::uint8_t>>(bytes, bytes + length); } catch (const std::bad_alloc&) { return false; }
    std::lock_guard<std::mutex> lock(mutex_);
    if (!latest_.active || latest_.generation != generation || header.sequence <= lastWireSequence_ || revision_ == UINT64_MAX) return false;
    latest_.frame = std::move(frame);
    latest_.revision = ++revision_;
    lastWireSequence_ = header.sequence;
    return true;
}

void FrameMailbox::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!latest_.active) return;
    latest_ = {{}, {}, ++generation_, ++revision_, false};
    lastWireSequence_ = 0;
}

bool FrameMailbox::trySnapshot(FrameSnapshot& output) const {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) return false;
    output = latest_;
    return true;
}

}
