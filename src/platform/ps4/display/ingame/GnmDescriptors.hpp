#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

constexpr std::uint32_t SdrEightBitVideoOutFormat = 0x80000000u;
constexpr std::uint32_t SdrTenBitVideoOutFormat = 0x88000000u;

enum class GpuMode {
    Unknown,
    Base,
    Neo,
};

enum class GnmDescriptorPolicy : std::uint8_t { Conservative, ObservedNeoTarget };

struct GnmImageDescriptorInput {
    std::uint64_t address{};
    std::uint64_t allocationBytes{};
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t pixelPitch{};
    std::uint32_t pixelFormat{};
    std::uint32_t tilingMode{};
    GpuMode gpuMode{GpuMode::Unknown};
};

struct GnmRgbaDescriptorInput {
    std::uint64_t address{};
    std::uint64_t allocationBytes{};
    std::uint64_t pixelBytes{};
};

struct GnmDescriptors {
    std::uint32_t image[8]{};
    std::uint32_t rgba[4]{};
};

enum class DescriptorError {
    None,
    UnsupportedFormat,
    UnknownGpuMode,
    UnverifiedNeoTiling,
    InvalidImage,
    InvalidRgba,
    OverlappingRanges,
    InvalidRectangle,
    WrongPixelBytes,
};

struct DescriptorResult {
    GnmDescriptors descriptors{};
    DescriptorError error{DescriptorError::InvalidImage};
    explicit operator bool() const { return error == DescriptorError::None; }
};

// Computes descriptor words only. It does not prove that a GPU allocation is valid, resident, or retired.
DescriptorResult buildGnmDescriptors(const GnmImageDescriptorInput& image, const GnmRgbaDescriptorInput& rgba, GnmDescriptorPolicy policy = GnmDescriptorPolicy::Conservative);

struct GnmOverlayRect {
    std::uint32_t x{};
    std::uint32_t y{};
    std::uint32_t width{};
    std::uint32_t height{};
};

struct GnmShaderTable {
    std::uint32_t words[0x230u / sizeof(std::uint32_t)]{};
};
static_assert(sizeof(GnmShaderTable) == 0x230u);

struct ShaderTableResult {
    GnmShaderTable table{};
    std::uint32_t dispatchGroupsX{};
    std::uint32_t dispatchGroupsY{};
    DescriptorError error{DescriptorError::InvalidImage};
    explicit operator bool() const { return error == DescriptorError::None; }
};

// Packs only the words read by osdrgba.ll. Its GPU allocation, upload, barriers, and retirement are separate concerns.
ShaderTableResult buildGnmShaderTable(const GnmImageDescriptorInput& image, const GnmRgbaDescriptorInput& rgba, const GnmOverlayRect& rect, GnmDescriptorPolicy policy = GnmDescriptorPolicy::Conservative);

}
