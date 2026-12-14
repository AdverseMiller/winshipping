#include "platform/ps4/display/ingame/CompositorPlan.hpp"

#include "platform/ps4/transport/RasterWire.h"

#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

PlanResult failure(PlanError error) { return {{}, error}; }

bool validRange(std::uint64_t address, std::uint64_t capacity) { return address && capacity && capacity <= std::numeric_limits<std::uint64_t>::max() - address; }

bool overlaps(std::uint64_t first, std::uint64_t firstCapacity, std::uint64_t second, std::uint64_t secondCapacity) { return first < second + secondCapacity && second < first + firstCapacity; }

bool surfaceValid(const RegisteredSurface& surface, GnmDescriptorPolicy policy) {
    if (!validRange(surface.address, surface.allocationBytes) || (surface.address & 255u) || !surface.generation) return false;
    if (surface.bufferCount < 2 || surface.bufferCount > 8 || surface.index >= surface.bufferCount || !(surface.registeredMask & (1u << surface.index))) return false;
    if (surface.width < 16 || surface.width > 4096 || surface.height < 16 || surface.height > 4096 || surface.pixelPitch < surface.width || surface.pixelPitch > 8192 || surface.tilingMode > 1) return false;
    if (surface.gpuMode == GpuMode::Neo && surface.tilingMode == 0u && (policy != GnmDescriptorPolicy::ObservedNeoTarget || surface.pixelFormat != SdrTenBitVideoOutFormat || surface.width != 1920u || surface.height != 1080u || surface.pixelPitch != 1920u || surface.allocationBytes < 8355840u)) return false;
    if (surface.pixelPitch & (surface.tilingMode ? 7u : 127u)) return false;
    if (surface.pixelFormat != ReferenceVideoOutFormat && surface.pixelFormat != SdrTenBitVideoOutFormat) return false;
    if (surface.gpuMode != GpuMode::Base && surface.gpuMode != GpuMode::Neo) return false;
    const std::uint64_t alignedHeight = (static_cast<std::uint64_t>(surface.height) + 15u) & ~15ull;
    const std::uint64_t minimumBytes = static_cast<std::uint64_t>(surface.pixelPitch) * alignedHeight * 4u;
    return surface.allocationBytes >= minimumBytes;
}

bool planeValid(const RegisteredSurface& surface, const RgbaPlane& plane, const WinshippingPs4RasterHeader& header) {
    if (!validRange(plane.pixelAddress, plane.pixelCapacity) || (plane.pixelAddress & 255u) || plane.frameSequence != header.sequence || plane.pixelCapacity < header.pixelBytes) return false;
    return !overlaps(plane.pixelAddress, plane.pixelCapacity, surface.address, surface.allocationBytes);
}

}

PlanResult prepareCompositorPlan(const RegisteredSurface& surface, const FlipSubmission& submission, const void* rasterFrame, std::size_t rasterLength, const RgbaPlane& plane, GnmDescriptorPolicy policy) {
    if (!submission.gnmFlip) return failure(PlanError::WrongSubmission);
    if (!surface.generation || submission.generation != surface.generation || submission.handle != surface.handle || submission.index != surface.index) return failure(PlanError::StaleSurface);
    if (!surfaceValid(surface, policy)) return failure(PlanError::UnsupportedSurface);
    WinshippingPs4RasterHeader header{};
    if (winshipping_ps4_validate_raster_frame(rasterFrame, rasterLength, 0, &header) != WINSHIPPING_PS4_RASTER_NONE || header.viewportWidth != surface.width || header.viewportHeight != surface.height) return failure(PlanError::InvalidFrame);
    if (!header.pixelBytes) return failure(PlanError::EmptyFrame);
    if (!planeValid(surface, plane, header)) return failure(PlanError::InvalidPlane);
    if (plane.lastGpuUseSerial && submission.completedGpuSerial < plane.lastGpuUseSerial) return failure(PlanError::PlaneStillInUse);
    const GnmImageDescriptorInput image{surface.address, surface.allocationBytes, surface.width, surface.height, surface.pixelPitch, surface.pixelFormat, surface.tilingMode, surface.gpuMode};
    const GnmRgbaDescriptorInput rgba{plane.pixelAddress, plane.pixelCapacity, header.pixelBytes};
    const GnmOverlayRect rect{header.contentX, header.contentY, header.contentWidth, header.contentHeight};
    const ShaderTableResult table = buildGnmShaderTable(image, rgba, rect, policy);
    if (!table) {
        if (table.error == DescriptorError::InvalidRgba || table.error == DescriptorError::OverlappingRanges) return failure(PlanError::InvalidPlane);
        if (table.error == DescriptorError::InvalidRectangle || table.error == DescriptorError::WrongPixelBytes) return failure(PlanError::InvalidFrame);
        return failure(PlanError::UnsupportedSurface);
    }
    CompositorPlan plan{};
    plan.surfaceAddress = surface.address;
    plan.pixelAddress = plane.pixelAddress;
    plan.frameSequence = header.sequence;
    plan.pixelBytes = header.pixelBytes;
    plan.surfaceWidth = surface.width;
    plan.surfaceHeight = surface.height;
    plan.surfacePitch = surface.pixelPitch;
    plan.descriptorTilingIndex = surface.tilingMode ? 8u : 10u;
    plan.osdXY = static_cast<std::uint32_t>(header.contentX) | (static_cast<std::uint32_t>(header.contentY) << 16);
    plan.osdWH = static_cast<std::uint32_t>(header.contentWidth) | (static_cast<std::uint32_t>(header.contentHeight) << 16);
    plan.dispatchGroupsX = table.dispatchGroupsX;
    plan.dispatchGroupsY = table.dispatchGroupsY;
    plan.shaderTable = table.table;
    return {plan, PlanError::None};
}

}
