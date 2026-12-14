#include "platform/ps4/display/ingame/VideoOutSurfaceVerifier.hpp"

#include "platform/ps4/display/ingame/GnmMemory.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumGpuAddress = 1ull << 48;
constexpr std::int32_t GpuReadWriteProtection = 0x30;

bool validGeometry(const VideoOutBufferAttributes& attributes) {
    if (attributes.pixelFormat != static_cast<std::int32_t>(SdrEightBitVideoOutFormat) && attributes.pixelFormat != static_cast<std::int32_t>(SdrTenBitVideoOutFormat)) return false;
    if (attributes.tilingMode != 0 && attributes.tilingMode != 1) return false;
    if (attributes.aspect != 0 || attributes.reserved[0] || attributes.reserved[1]) return false;
    if (attributes.width < 16u || attributes.width > 4096u || attributes.height < 16u || attributes.height > 4096u || attributes.pixelPitch < attributes.width || attributes.pixelPitch > 8192u) return false;
    return !(attributes.pixelPitch & (attributes.tilingMode ? 7u : 127u));
}

bool requiredSurfaceBytes(const VideoOutBufferAttributes& attributes, std::uint64_t& bytes) {
    const std::uint64_t roundedHeight = (static_cast<std::uint64_t>(attributes.height) + 15u) & ~15ull;
    const std::uint64_t pitch = attributes.pixelPitch;
    if (!pitch || !roundedHeight || pitch > std::numeric_limits<std::uint64_t>::max() / roundedHeight / 4u) return false;
    bytes = pitch * roundedHeight * 4u;
    return true;
}

struct ProtectionRegion {
    std::uint64_t begin{};
    std::uint64_t end{};
    std::int32_t protection{};
};

bool queryRegion(const VideoOutSurfaceProtectionOps& ops, std::uint64_t address, ProtectionRegion& region) {
    void* begin = nullptr;
    void* end = nullptr;
    std::int32_t protection = 0;
    if (ops.query(ops.context, reinterpret_cast<void*>(static_cast<std::uintptr_t>(address)), &begin, &end, &protection) != 0) return false;
    region = {static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(begin)), static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(end)), protection};
    return true;
}

bool pageIsGpuWritable(const ProtectionRegion& region, std::uint64_t cursor, std::uint64_t pageEnd) {
    return region.begin <= cursor && region.end >= pageEnd && region.end <= MaximumGpuAddress && (region.protection & GpuReadWriteProtection) == GpuReadWriteProtection;
}

}

bool verifyVideoOutSurface(const VideoOutSurfaceProtectionOps& ops, std::uint64_t address, const VideoOutBufferAttributes& attributes, VerifiedVideoOutBuffer& output) {
    if (!ops.query || !validGeometry(attributes) || address < 0x10000u || address >= MaximumGpuAddress || (address & 255u) || address > std::numeric_limits<std::uintptr_t>::max()) return false;
    std::uint64_t requiredBytes = 0;
    if (!requiredSurfaceBytes(attributes, requiredBytes) || requiredBytes > MaximumGpuAddress - address) return false;
    const std::uint64_t surfaceEnd = address + requiredBytes;
    for (std::uint64_t cursor = address; cursor < surfaceEnd;) {
        const std::uint64_t nextPage = (cursor & ~(static_cast<std::uint64_t>(GnmMemoryPageBytes) - 1u)) + GnmMemoryPageBytes;
        const std::uint64_t pageEnd = std::min(nextPage, surfaceEnd);
        ProtectionRegion first{};
        ProtectionRegion second{};
        if (!queryRegion(ops, cursor, first) || !queryRegion(ops, cursor, second)) return false;
        if (!pageIsGpuWritable(first, cursor, pageEnd) || first.begin != second.begin || first.end != second.end || first.protection != second.protection) return false;
        cursor = pageEnd;
    }
    output = {address, requiredBytes};
    return true;
}

}
