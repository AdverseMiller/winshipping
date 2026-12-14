#pragma once

#include "platform/ps4/display/ingame/CompositorPlan.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

namespace Winshipping::Ps4::Ingame {

struct NativeFirstSurfaceSample {
    RegisteredSurface surface{};
    std::uint32_t rasterBytes{};
    std::uint32_t rasterError{};
    std::uint16_t viewportWidth{};
    std::uint16_t viewportHeight{};
    std::uint16_t contentWidth{};
    std::uint16_t contentHeight{};
};

// The first callback with both a staged frame and tracked VideoOut surface
// publishes one immutable record. A debugger may accept the payload only when
// phase is 2; phase 1 means a read raced the one-time writer.
struct NativeFirstSurfaceTrace {
    bool capture(const RegisteredSurface& surface, const void* raster, std::size_t bytes) noexcept {
        std::uint32_t idle = 0u;
        if (!phase.compare_exchange_strong(idle, 1u, std::memory_order_acq_rel, std::memory_order_acquire)) return false;
        WinshippingPs4RasterHeader header{};
        const WinshippingPs4RasterError error = winshipping_ps4_validate_raster_frame(raster, bytes, 0u, &header);
        if (error != WINSHIPPING_PS4_RASTER_NONE && raster && bytes >= sizeof(header)) std::memcpy(&header, raster, sizeof(header));
        sample = {surface, bytes > std::numeric_limits<std::uint32_t>::max() ? std::numeric_limits<std::uint32_t>::max() : static_cast<std::uint32_t>(bytes), static_cast<std::uint32_t>(error), header.viewportWidth, header.viewportHeight, header.contentWidth, header.contentHeight};
        phase.store(2u, std::memory_order_release);
        return true;
    }

    bool snapshot(NativeFirstSurfaceSample& output) const noexcept {
        if (phase.load(std::memory_order_acquire) != 2u) return false;
        output = sample;
        return true;
    }

    std::atomic<std::uint32_t> phase{0u};
    NativeFirstSurfaceSample sample{};
};

static_assert(std::is_standard_layout_v<NativeFirstSurfaceSample>);
static_assert(std::is_standard_layout_v<NativeFirstSurfaceTrace>);
static_assert(sizeof(RegisteredSurface) == 64u);
static_assert(sizeof(NativeFirstSurfaceSample) == 80u);
static_assert(offsetof(NativeFirstSurfaceTrace, sample) == 8u);
static_assert(sizeof(NativeFirstSurfaceTrace) == 88u);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Ingame::NativeFirstSurfaceTrace winshipping_ps4_first_surface_trace;
