#include "platform/ps4/display/ingame/GnmDescriptors.hpp"

#include <cassert>
#include <array>
#include <cstdint>
#include <cstring>

using namespace Winshipping::Ps4::Ingame;

int main() {
    GnmImageDescriptorInput image{};
    image.address = 0x1200000000ull;
    image.allocationBytes = 1920ull * 1088u * 4u;
    image.width = 1920;
    image.height = 1080;
    image.pixelPitch = 1920;
    image.pixelFormat = SdrTenBitVideoOutFormat;
    image.tilingMode = 0;
    image.gpuMode = GpuMode::Base;
    GnmRgbaDescriptorInput rgba{0x1300000000ull, 17u * 9u * 4u, 17u * 9u * 4u};

    const DescriptorResult tenBitBase = buildGnmDescriptors(image, rgba);
    assert(tenBitBase);
    assert(tenBitBase.descriptors.image[0] == static_cast<std::uint32_t>(image.address >> 8));
    assert(tenBitBase.descriptors.image[1] == 9u << 20);
    assert(tenBitBase.descriptors.image[2] == 0x010dc77fu);
    assert(tenBitBase.descriptors.image[3] == 0x90a00facu);
    assert(tenBitBase.descriptors.image[4] == 0x00efe000u);
    assert(tenBitBase.descriptors.image[5] == 0 && tenBitBase.descriptors.image[6] == 0 && tenBitBase.descriptors.image[7] == 0);
    assert(tenBitBase.descriptors.rgba[0] == static_cast<std::uint32_t>(rgba.address));
    assert(tenBitBase.descriptors.rgba[1] == 0x13 && tenBitBase.descriptors.rgba[2] == 612 && tenBitBase.descriptors.rgba[3] == 0x00027facu);

    GnmOverlayRect rect{100, 200, 17, 9};
    const ShaderTableResult table = buildGnmShaderTable(image, rgba, rect);
    assert(table && table.dispatchGroupsX == 3 && table.dispatchGroupsY == 2);
    for (std::size_t index = 0; index < 8; ++index) assert(table.table.words[0x20u / 4u + index] == tenBitBase.descriptors.image[index]);
    for (std::size_t index = 0; index < 4; ++index) assert(table.table.words[0x210u / 4u + index] == tenBitBase.descriptors.rgba[index]);
    assert(table.table.words[0] == 0 && table.table.words[0x220u / 4u] == 0 && table.table.words[0x224u / 4u] == 0);
    assert(table.table.words[0x228u / 4u] == (100u | (200u << 16)) && table.table.words[0x22cu / 4u] == (17u | (9u << 16)));
    rect.x = 1910;
    assert(buildGnmShaderTable(image, rgba, rect).error == DescriptorError::InvalidRectangle);
    rect.x = 100;
    rgba.pixelBytes -= 4u;
    assert(buildGnmShaderTable(image, rgba, rect).error == DescriptorError::WrongPixelBytes);
    rgba.pixelBytes += 4u;

    image.gpuMode = GpuMode::Neo;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::UnverifiedNeoTiling);
    image.address = 0x20c0000000ull;
    // Live target scanout sampling T# entries, independently captured twice. Word 3 marks them read-only and swaps R/B.
    const std::array<std::array<std::uint32_t, 8>, 2> observedReadDescriptors{{{{0x20c00000u, 0x00900000u, 0x710dc77fu, 0x94a00f2eu, 0x00efe000u, 0u, 0x01000000u, 0u}}, {{0x20c10000u, 0x00900000u, 0x710dc77fu, 0x94a00f2eu, 0x00efe000u, 0u, 0x01000000u, 0u}}}};
    for (std::size_t index = 0; index < observedReadDescriptors.size(); ++index) {
        image.address = 0x20c0000000ull + index * 0x1000000ull;
        const DescriptorResult writable = buildGnmDescriptors(image, rgba, GnmDescriptorPolicy::ObservedNeoTarget);
        assert(writable && writable.descriptors.image[2] == 0x710dc77fu && writable.descriptors.image[3] == 0x90a00facu && writable.descriptors.image[6] == 0x01000000u);
        std::array<std::uint32_t, 8> sampledRead{};
        std::memcpy(sampledRead.data(), writable.descriptors.image, sizeof(writable.descriptors.image));
        sampledRead[3] = 0x94a00f2eu;
        assert(std::memcmp(sampledRead.data(), observedReadDescriptors[index].data(), sizeof(writable.descriptors.image)) == 0);
        assert((sampledRead[3] & (1u << 26)) != 0u && (writable.descriptors.image[3] & (1u << 26)) == 0u);
        assert(buildGnmDescriptors(image, rgba).error == DescriptorError::UnverifiedNeoTiling);
    }
    image.address = 0x20c0000000ull;
    image.width = 1919u;
    assert(buildGnmDescriptors(image, rgba, GnmDescriptorPolicy::ObservedNeoTarget).error == DescriptorError::UnverifiedNeoTiling);
    image.width = 1920u;
    image.pixelFormat = SdrEightBitVideoOutFormat;
    assert(buildGnmDescriptors(image, rgba, GnmDescriptorPolicy::ObservedNeoTarget).error == DescriptorError::UnverifiedNeoTiling);
    image.pixelFormat = SdrTenBitVideoOutFormat;
    image.pixelPitch = 2048u;
    assert(buildGnmDescriptors(image, rgba, GnmDescriptorPolicy::ObservedNeoTarget).error == DescriptorError::UnverifiedNeoTiling);
    image.pixelPitch = 1920u;
    image.allocationBytes--;
    assert(buildGnmDescriptors(image, rgba, GnmDescriptorPolicy::ObservedNeoTarget).error == DescriptorError::UnverifiedNeoTiling);
    image.allocationBytes++;
    image.tilingMode = 1;
    const DescriptorResult tenBitLinear = buildGnmDescriptors(image, rgba);
    assert(tenBitLinear && tenBitLinear.descriptors.image[6] == 0);
    assert(tenBitLinear.descriptors.image[3] == 0x90800facu);
    image.pixelFormat = SdrEightBitVideoOutFormat;
    const DescriptorResult eightBit = buildGnmDescriptors(image, rgba);
    assert(eightBit && eightBit.descriptors.image[1] == 10u << 20);

    image.pixelFormat = 0x88740000u;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::UnsupportedFormat);
    image.pixelFormat = SdrTenBitVideoOutFormat;
    image.gpuMode = GpuMode::Unknown;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::UnknownGpuMode);
    image.gpuMode = GpuMode::Base;
    image.allocationBytes--;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::InvalidImage);
    image.allocationBytes++;
    image.address++;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::InvalidImage);
    image.address--;
    image.address = 1ull << 48;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::InvalidImage);
    image.address = 0x1200000000ull;
    image.tilingMode = 0;
    image.pixelPitch = 1928;
    image.allocationBytes = 1928ull * 1088u * 4u;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::InvalidImage);
    image.pixelPitch = 1920;
    image.allocationBytes = 1920ull * 1088u * 4u;
    image.tilingMode = 2;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::InvalidImage);
    image.tilingMode = 0;
    rgba.pixelBytes = rgba.allocationBytes + 4u;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::InvalidRgba);
    rgba.pixelBytes -= 4u;
    rgba.address = image.address + 0x1000u;
    assert(buildGnmDescriptors(image, rgba).error == DescriptorError::OverlappingRanges);
    return 0;
}
