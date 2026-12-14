#include "platform/ps4/game/RuntimePresenterRegistration.hpp"

#include "platform/ps4/transport/RasterWire.h"

#include <cstdint>

namespace Winshipping::Ps4::Game {

bool validRuntimeViewport(OverlayViewport viewport) {
    return viewport && viewport.width <= WINSHIPPING_PS4_RASTER_MAX_DIMENSION && viewport.height <= WINSHIPPING_PS4_RASTER_MAX_DIMENSION && static_cast<std::uint64_t>(viewport.width) * viewport.height * 4u <= WINSHIPPING_PS4_RASTER_MAX_PIXEL_BYTES;
}

bool RuntimePresenterRegistration::configure(RuntimeFrameSink sink, OverlayViewport viewport, bool running) {
    if (running) return false;
    const bool empty = !sink.open && !sink.present && !sink.close;
    if (empty) {
        if (viewport.width || viewport.height) return false;
        sink_ = {};
        viewport_ = {};
        return true;
    }
    if (!sink.open || !sink.present || !sink.close || !validRuntimeViewport(viewport)) return false;
    sink_ = sink;
    viewport_ = viewport;
    return true;
}

bool RuntimePresenterRegistration::ready() const { return sink_.open && sink_.present && sink_.close && validRuntimeViewport(viewport_); }

}
