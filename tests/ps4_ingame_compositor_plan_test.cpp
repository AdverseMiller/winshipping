#include "platform/ps4/display/ingame/CompositorPlan.hpp"
#include "platform/ps4/transport/RasterWire.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

using namespace Winshipping::Ps4::Ingame;

namespace {

std::vector<std::uint8_t> makeFrame(std::uint64_t sequence, std::uint16_t x, std::uint16_t y, std::uint16_t width, std::uint16_t height) {
    WinshippingPs4RasterHeader header{};
    header.sequence = sequence;
    header.magic = WINSHIPPING_PS4_RASTER_MAGIC;
    header.version = WINSHIPPING_PS4_RASTER_VERSION;
    header.headerBytes = sizeof(header);
    header.viewportWidth = 1920;
    header.viewportHeight = 1080;
    header.contentX = x;
    header.contentY = y;
    header.contentWidth = width;
    header.contentHeight = height;
    header.pixelFormat = WINSHIPPING_PS4_RASTER_FORMAT_RGBA8;
    header.strideBytes = static_cast<std::uint32_t>(width) * 4u;
    header.pixelBytes = header.strideBytes * height;
    header.totalBytes = static_cast<std::uint32_t>(sizeof(header)) + header.pixelBytes;
    std::vector<std::uint8_t> frame(header.totalBytes);
    std::memcpy(frame.data(), &header, sizeof(header));
    for (std::size_t index = sizeof(header); index < frame.size(); ++index) frame[index] = static_cast<std::uint8_t>(index * 73u);
    return frame;
}

void setHeader(std::vector<std::uint8_t>& frame, const WinshippingPs4RasterHeader& header) { std::memcpy(frame.data(), &header, sizeof(header)); }

}

int main() {
    assert(!PlanResult{});
    RegisteredSurface surface{};
    surface.address = 0x200000;
    surface.allocationBytes = 1920ull * 1088u * 4u;
    surface.handle = 3;
    surface.index = 1;
    surface.generation = 7;
    surface.registeredMask = 0b111;
    surface.bufferCount = 3;
    surface.width = 1920;
    surface.height = 1080;
    surface.pixelPitch = 1920;
    surface.pixelFormat = ReferenceVideoOutFormat;
    surface.tilingMode = 1;
    surface.gpuMode = GpuMode::Base;

    FlipSubmission submission{3, 1, 7, 5, true};
    std::vector<std::uint8_t> frame = makeFrame(11, 100, 200, 17, 9);
    RgbaPlane plane{0x2100000, frame.size() - sizeof(WinshippingPs4RasterHeader), 5, 11};
    const PlanResult accepted = prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane);
    assert(accepted);
    assert(accepted.plan.surfaceAddress == surface.address && accepted.plan.pixelAddress == plane.pixelAddress && accepted.plan.frameSequence == 11);
    assert(accepted.plan.pixelBytes == 17u * 9u * 4u && accepted.plan.descriptorTilingIndex == 8);
    assert(accepted.plan.osdXY == (100u | (200u << 16)) && accepted.plan.osdWH == (17u | (9u << 16)));
    assert(accepted.plan.dispatchGroupsX == 3 && accepted.plan.dispatchGroupsY == 2);
    assert(accepted.plan.shaderTable.words[0x24u / 4u] == 10u << 20);
    assert(accepted.plan.shaderTable.words[0x218u / 4u] == 17u * 9u * 4u);
    assert(accepted.plan.shaderTable.words[0x228u / 4u] == accepted.plan.osdXY);
    assert(accepted.plan.shaderTable.words[0x22cu / 4u] == accepted.plan.osdWH);
    assert(frame[sizeof(WinshippingPs4RasterHeader)] != frame[sizeof(WinshippingPs4RasterHeader) + 1]);

    submission.gnmFlip = false;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::WrongSubmission);
    submission.gnmFlip = true;
    submission.generation = 8;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::StaleSurface);
    submission.generation = 7;
    surface.pixelFormat = SdrTenBitVideoOutFormat;
    const PlanResult tenBit = prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane);
    assert(tenBit && tenBit.plan.shaderTable.words[0x24u / 4u] == 9u << 20);
    surface.tilingMode = 0;
    const PlanResult tenBitTiledBase = prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane);
    assert(tenBitTiledBase && tenBitTiledBase.plan.descriptorTilingIndex == 10u && tenBitTiledBase.plan.shaderTable.words[0x24u / 4u] == 9u << 20);
    surface.gpuMode = GpuMode::Unknown;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::UnsupportedSurface);
    surface.gpuMode = GpuMode::Neo;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::UnsupportedSurface);
    surface.tilingMode = 1;
    const PlanResult tenBitLinearNeo = prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane);
    assert(tenBitLinearNeo && tenBitLinearNeo.plan.descriptorTilingIndex == 8u && tenBitLinearNeo.plan.shaderTable.words[0x38u / 4u] == 0);
    surface.gpuMode = GpuMode::Base;
    surface.pixelFormat = 0x88740000;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::UnsupportedSurface);
    surface.pixelFormat = 0x80002200;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::UnsupportedSurface);
    surface.pixelFormat = ReferenceVideoOutFormat;
    surface.bufferCount = 1;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::UnsupportedSurface);
    surface.bufferCount = 3;
    surface.registeredMask = 0b101;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::UnsupportedSurface);
    surface.registeredMask = 0b111;

    WinshippingPs4RasterHeader header{};
    std::memcpy(&header, frame.data(), sizeof(header));
    header.contentX = 1910;
    setHeader(frame, header);
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::InvalidFrame);
    header.contentX = 100;
    header.strideBytes += 4;
    setHeader(frame, header);
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::InvalidFrame);
    header.strideBytes -= 4;
    setHeader(frame, header);
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size() - 1, plane).error == PlanError::InvalidFrame);

    plane.frameSequence = 10;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::InvalidPlane);
    plane.frameSequence = 11;
    plane.pixelCapacity = header.pixelBytes - 4u;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::InvalidPlane);
    plane.pixelCapacity = header.pixelBytes;
    plane.pixelAddress = std::numeric_limits<std::uint64_t>::max() - 127u;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::InvalidPlane);
    plane.pixelAddress = surface.address + 4096;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::InvalidPlane);
    plane.pixelAddress = 0x2100000;
    plane.lastGpuUseSerial = 6;
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::PlaneStillInUse);

    plane.lastGpuUseSerial = 5;
    frame = makeFrame(12, 1919, 1079, 1, 1);
    plane.frameSequence = 12;
    const PlanResult onePixel = prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane);
    assert(onePixel && onePixel.plan.pixelBytes == 4 && onePixel.plan.dispatchGroupsX == 1 && onePixel.plan.dispatchGroupsY == 1);
    assert(onePixel.plan.osdXY == (1919u | (1079u << 16)) && onePixel.plan.osdWH == (1u | (1u << 16)));

    frame = makeFrame(12, 0, 0, 0, 0);
    assert(prepareCompositorPlan(surface, submission, frame.data(), frame.size(), plane).error == PlanError::EmptyFrame);
    return 0;
}
