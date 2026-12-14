#include "platform/ps4/display/ingame/GnmDescriptors.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

// Adapted from VCFG classic/source/fg8_table.h, MIT licensed; see VCFG-LICENSE.txt.
constexpr std::uint64_t GpuAddressLimit = 1ull << 48;

bool validGpuRange(std::uint64_t address, std::uint64_t capacity) { return address && !(address & 255u) && capacity && address < GpuAddressLimit && capacity <= GpuAddressLimit - address; }

bool validImage(const GnmImageDescriptorInput& image) {
    if (!validGpuRange(image.address, image.allocationBytes) || image.tilingMode > 1) return false;
    if (image.width < 16 || image.width > 4096 || image.height < 16 || image.height > 4096) return false;
    if (image.pixelPitch < image.width || image.pixelPitch > 8192 || (image.pixelPitch & (image.tilingMode ? 7u : 127u))) return false;
    const std::uint64_t alignedHeight = (static_cast<std::uint64_t>(image.height) + 15u) & ~15ull;
    return image.allocationBytes >= static_cast<std::uint64_t>(image.pixelPitch) * alignedHeight * 4u;
}

bool observedNeoTargetImage(const GnmImageDescriptorInput& image) { return image.gpuMode == GpuMode::Neo && image.tilingMode == 0u && image.pixelFormat == SdrTenBitVideoOutFormat && image.width == 1920u && image.height == 1080u && image.pixelPitch == 1920u && image.allocationBytes >= 8355840u; }

bool validRgba(const GnmRgbaDescriptorInput& rgba) { return validGpuRange(rgba.address, rgba.allocationBytes) && rgba.pixelBytes >= 4u && !(rgba.pixelBytes & 3u) && rgba.pixelBytes <= 0xffffffffull && rgba.pixelBytes <= rgba.allocationBytes; }

bool overlaps(const GnmImageDescriptorInput& image, const GnmRgbaDescriptorInput& rgba) { return image.address < rgba.address + rgba.allocationBytes && rgba.address < image.address + image.allocationBytes; }

}

DescriptorResult buildGnmDescriptors(const GnmImageDescriptorInput& image, const GnmRgbaDescriptorInput& rgba, GnmDescriptorPolicy policy) {
    if (image.pixelFormat != SdrEightBitVideoOutFormat && image.pixelFormat != SdrTenBitVideoOutFormat) return {{}, DescriptorError::UnsupportedFormat};
    if (image.gpuMode != GpuMode::Base && image.gpuMode != GpuMode::Neo) return {{}, DescriptorError::UnknownGpuMode};
    const bool observedNeo = image.gpuMode == GpuMode::Neo && image.tilingMode == 0u && policy == GnmDescriptorPolicy::ObservedNeoTarget && observedNeoTargetImage(image);
    if (image.gpuMode == GpuMode::Neo && image.tilingMode == 0u && !observedNeo) return {{}, DescriptorError::UnverifiedNeoTiling};
    if (!validImage(image)) return {{}, DescriptorError::InvalidImage};
    if (!validRgba(rgba)) return {{}, DescriptorError::InvalidRgba};
    if (overlaps(image, rgba)) return {{}, DescriptorError::OverlappingRanges};

    const std::uint32_t tilingIndex = image.tilingMode ? 8u : 10u;
    const std::uint32_t dataFormat = image.pixelFormat == SdrTenBitVideoOutFormat ? 9u : 10u;
    GnmDescriptors output{};
    output.image[0] = static_cast<std::uint32_t>(image.address >> 8);
    output.image[1] = static_cast<std::uint32_t>((image.address >> 40) & 0xffu) | (dataFormat << 20);
    output.image[2] = (image.width - 1u) | ((image.height - 1u) << 14) | (observedNeo ? 7u << 28 : 0u);
    // Keep VCFG's writable image.store selector/memory-type shape. The game's sampled T# sets read-only mtype2 and different selectors.
    output.image[3] = 4u | (5u << 3) | (6u << 6) | (7u << 9) | (tilingIndex << 20) | (9u << 28);
    output.image[4] = (image.pixelPitch - 1u) << 13;
    output.image[6] = observedNeo ? 1u << 24 : 0u;
    output.rgba[0] = static_cast<std::uint32_t>(rgba.address);
    output.rgba[1] = static_cast<std::uint32_t>((rgba.address >> 32) & 0xffffu);
    output.rgba[2] = static_cast<std::uint32_t>(rgba.pixelBytes);
    output.rgba[3] = 0x00027facu;
    return {output, DescriptorError::None};
}

ShaderTableResult buildGnmShaderTable(const GnmImageDescriptorInput& image, const GnmRgbaDescriptorInput& rgba, const GnmOverlayRect& rect, GnmDescriptorPolicy policy) {
    const DescriptorResult descriptors = buildGnmDescriptors(image, rgba, policy);
    if (!descriptors) return {{}, 0, 0, descriptors.error};
    if (!rect.width || !rect.height || rect.width > image.width || rect.height > image.height || rect.x > image.width - rect.width || rect.y > image.height - rect.height) return {{}, 0, 0, DescriptorError::InvalidRectangle};
    if (rgba.pixelBytes != static_cast<std::uint64_t>(rect.width) * rect.height * 4u) return {{}, 0, 0, DescriptorError::WrongPixelBytes};

    GnmShaderTable table{};
    for (std::size_t index = 0; index < 8; ++index) table.words[0x20u / 4u + index] = descriptors.descriptors.image[index];
    for (std::size_t index = 0; index < 4; ++index) table.words[0x210u / 4u + index] = descriptors.descriptors.rgba[index];
    table.words[0x228u / 4u] = rect.x | (rect.y << 16);
    table.words[0x22cu / 4u] = rect.width | (rect.height << 16);
    return {table, (rect.width + 7u) / 8u, (rect.height + 7u) / 8u, DescriptorError::None};
}

}
