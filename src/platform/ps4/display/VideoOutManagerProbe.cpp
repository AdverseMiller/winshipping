#include "VideoOutManagerProbe.hpp"

#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cstring>
#include <limits>

namespace Winshipping::Ps4::Display {
namespace {

constexpr std::uint64_t ManagerGlobalRva = 0x1541B068;
constexpr std::uint64_t ManagerVtableRva = 0x0EF2D870;
constexpr std::uint64_t MaxUserPointer = 0x0000800000000000ULL;
constexpr std::uint32_t FormatDefault = 0x88000000u;
constexpr std::uint32_t FormatAlternate = 0x88740000u;
constexpr std::int32_t MaximumInferredRegistrationGroups = 4;
constexpr std::size_t ManagerBytes = 0xC0;
constexpr std::size_t EntryBytes = 0xB8;

bool addAddress(std::uint64_t base, std::uint64_t offset, std::uint64_t& output) {
    if (base > std::numeric_limits<std::uint64_t>::max() - offset) return false;
    output = base + offset;
    return true;
}

bool pointer(std::uint64_t address, std::uint64_t alignment) { return address >= 0x10000 && address < MaxUserPointer && (address & (alignment - 1u)) == 0; }

template <class T> T field(const std::uint8_t *bytes, std::size_t offset) {
    T result{};
    std::memcpy(&result, bytes + offset, sizeof(result));
    return result;
}

ManagerProbeResult fail(ManagerProbeError error) { return {{}, error}; }

bool matchesBuild(std::uint64_t imageBase, ReadMemory reader, void *context) {
    constexpr std::size_t MaxBuildBytes = 128;
    const auto expected = Offsets::BuildString;
    if (expected.empty() || (expected.size() + 1u) * 2u > MaxBuildBytes) return false;
    std::uint64_t address{};
    if (!addAddress(imageBase, Offsets::BuildStringRva, address)) return false;
    std::array<std::uint8_t, MaxBuildBytes> encoded{};
    if (!reader(context, address, encoded.data(), (expected.size() + 1u) * 2u)) return false;
    for (std::size_t index = 0; index < expected.size(); ++index) {
        if (encoded[index * 2u] != static_cast<std::uint8_t>(expected[index]) || encoded[index * 2u + 1u] != 0) return false;
    }
    return encoded[expected.size() * 2u] == 0 && encoded[expected.size() * 2u + 1u] == 0;
}

}

ManagerProbeResult probeVideoOutManager(std::uint64_t imageBase, ReadMemory reader, void *context) {
    if (!reader || !pointer(imageBase, 0x1000)) return fail(ManagerProbeError::InvalidInput);
    if (!matchesBuild(imageBase, reader, context)) return fail(ManagerProbeError::BuildMismatch);
    std::uint64_t globalAddress{};
    std::uint64_t expectedVtable{};
    if (!addAddress(imageBase, ManagerGlobalRva, globalAddress) || !addAddress(imageBase, ManagerVtableRva, expectedVtable)) return fail(ManagerProbeError::InvalidInput);
    std::uint64_t managerAddress{};
    if (!reader(context, globalAddress, &managerAddress, sizeof(managerAddress))) return fail(ManagerProbeError::UnreadableGlobal);
    if (!pointer(managerAddress, 8)) return fail(ManagerProbeError::InvalidManagerPointer);
    std::array<std::uint8_t, ManagerBytes> manager{};
    if (!reader(context, managerAddress, manager.data(), manager.size())) return fail(ManagerProbeError::UnreadableManager);
    if (field<std::uint64_t>(manager.data(), 0x00) != expectedVtable) return fail(ManagerProbeError::VtableMismatch);
    VideoOutManagerCandidate candidate{};
    candidate.managerAddress = managerAddress;
    candidate.handle = field<std::int32_t>(manager.data(), 0x88);
    const auto registrationGroup = field<std::int32_t>(manager.data(), 0x8C);
    if (registrationGroup >= 0 && registrationGroup < MaximumInferredRegistrationGroups) candidate.inferredRegistrationGroup = registrationGroup;
    candidate.width = field<std::uint32_t>(manager.data(), 0x78);
    candidate.height = field<std::uint32_t>(manager.data(), 0x7C);
    candidate.bufferArrayAddress = field<std::uint64_t>(manager.data(), 0x90);
    candidate.bufferCount = field<std::uint32_t>(manager.data(), 0x98);
    if (candidate.handle < 0) return fail(ManagerProbeError::InvalidHandle);
    if (candidate.width < 320 || candidate.width > 8192 || candidate.height < 200 || candidate.height > 4320) return fail(ManagerProbeError::InvalidGeometry);
    const auto selector = field<std::uint8_t>(manager.data(), 0xBC);
    if (selector > 1) return fail(ManagerProbeError::InvalidFormatSelector);
    candidate.inferredPixelFormat = selector ? FormatAlternate : FormatDefault;
    candidate.inferredTilingMode = 0;
    if (!candidate.bufferCount || candidate.bufferCount > candidate.buffers.size()) return fail(ManagerProbeError::InvalidBufferCount);
    if (!pointer(candidate.bufferArrayAddress, 8)) return fail(ManagerProbeError::InvalidBufferArray);
    std::array<std::uint64_t, 8> entries{};
    if (!reader(context, candidate.bufferArrayAddress, entries.data(), candidate.bufferCount * sizeof(entries.front()))) return fail(ManagerProbeError::UnreadableBufferArray);
    std::uint32_t commonPitch{};
    for (std::size_t index = 0; index < candidate.bufferCount; ++index) {
        if (!pointer(entries[index], 8)) return fail(ManagerProbeError::InvalidBufferEntry);
        std::array<std::uint8_t, EntryBytes> entry{};
        if (!reader(context, entries[index], entry.data(), entry.size())) return fail(ManagerProbeError::UnreadableBufferEntry);
        const auto encodedPitch = field<std::uint32_t>(entry.data(), 0x90);
        const auto pitch = ((encodedPitch >> 13u) & 0x3FFFu) + 1u;
        const auto surface = field<std::uint64_t>(entry.data(), 0xB0);
        if (!pointer(surface, 256)) return fail(ManagerProbeError::InvalidSurface);
        if (pitch < candidate.width || pitch > 8192 || (commonPitch && pitch != commonPitch)) return fail(ManagerProbeError::InvalidPitch);
        for (std::size_t prior = 0; prior < index; ++prior) {
            if (surface == candidate.buffers[prior].surfaceAddress) return fail(ManagerProbeError::InvalidSurface);
        }
        candidate.buffers[index] = {entries[index], surface, pitch};
        commonPitch = pitch;
    }
    return {candidate, ManagerProbeError::None};
}

}
