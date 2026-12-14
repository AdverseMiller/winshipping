#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Winshipping::Ps4::Display {

using ReadMemory = bool (*)(void *context, std::uint64_t address, void *output, std::size_t length);

struct ManagerBufferCandidate {
    std::uint64_t entryAddress{};
    std::uint64_t surfaceAddress{};
    std::uint32_t inferredPixelPitch{};
};

struct VideoOutManagerCandidate {
    std::uint64_t managerAddress{};
    std::uint64_t bufferArrayAddress{};
    std::int32_t handle{};
    std::optional<std::int32_t> inferredRegistrationGroup{};
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t inferredPixelFormat{};
    std::uint32_t inferredTilingMode{};
    std::uint32_t bufferCount{};
    std::array<ManagerBufferCandidate, 8> buffers{};
};

enum class ManagerProbeError {
    None,
    InvalidInput,
    BuildMismatch,
    UnreadableGlobal,
    InvalidManagerPointer,
    UnreadableManager,
    VtableMismatch,
    InvalidHandle,
    InvalidGeometry,
    InvalidFormatSelector,
    InvalidBufferCount,
    InvalidBufferArray,
    UnreadableBufferArray,
    InvalidBufferEntry,
    UnreadableBufferEntry,
    InvalidSurface,
    InvalidPitch,
};

struct ManagerProbeResult {
    VideoOutManagerCandidate candidate{};
    ManagerProbeError error{ManagerProbeError::InvalidInput};
    explicit operator bool() const { return error == ManagerProbeError::None; }
};

ManagerProbeResult probeVideoOutManager(std::uint64_t imageBase, ReadMemory reader, void *context);

}
