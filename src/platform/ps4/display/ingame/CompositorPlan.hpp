#pragma once

#include "platform/ps4/display/ingame/GnmDescriptors.hpp"

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

constexpr std::uint32_t ReferenceVideoOutFormat = SdrEightBitVideoOutFormat;

struct RegisteredSurface {
    std::uint64_t address{};
    std::uint64_t allocationBytes{};
    std::uint32_t handle{};
    std::uint32_t index{};
    std::uint32_t generation{};
    std::uint32_t registeredMask{};
    std::uint32_t bufferCount{};
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t pixelPitch{};
    std::uint32_t pixelFormat{};
    std::uint32_t tilingMode{};
    GpuMode gpuMode{GpuMode::Unknown};
    std::int32_t registrationGroup{-1};
};

struct FlipSubmission {
    std::uint32_t handle{};
    std::uint32_t index{};
    std::uint32_t generation{};
    std::uint64_t completedGpuSerial{};
    bool gnmFlip{};
};

struct RgbaPlane {
    std::uint64_t pixelAddress{};
    std::uint64_t pixelCapacity{};
    std::uint64_t lastGpuUseSerial{};
    std::uint64_t frameSequence{};
};

enum class PlanError {
    None,
    Uninitialized,
    WrongSubmission,
    StaleSurface,
    UnsupportedSurface,
    InvalidFrame,
    EmptyFrame,
    InvalidPlane,
    PlaneStillInUse,
};

struct CompositorPlan {
    std::uint64_t surfaceAddress{};
    std::uint64_t pixelAddress{};
    std::uint64_t frameSequence{};
    std::uint32_t pixelBytes{};
    std::uint32_t surfaceWidth{};
    std::uint32_t surfaceHeight{};
    std::uint32_t surfacePitch{};
    std::uint32_t descriptorTilingIndex{};
    std::uint32_t osdXY{};
    std::uint32_t osdWH{};
    std::uint32_t dispatchGroupsX{};
    std::uint32_t dispatchGroupsY{};
    GnmShaderTable shaderTable{};
};

struct PlanResult {
    CompositorPlan plan{};
    PlanError error{PlanError::Uninitialized};
    explicit operator bool() const { return error == PlanError::None; }
};

PlanResult prepareCompositorPlan(const RegisteredSurface& surface, const FlipSubmission& submission, const void* rasterFrame, std::size_t rasterLength, const RgbaPlane& plane, GnmDescriptorPolicy policy = GnmDescriptorPolicy::Conservative);

}
