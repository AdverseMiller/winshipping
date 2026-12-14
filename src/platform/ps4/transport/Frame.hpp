#pragma once

#include "platform/ps4/transport/Wire.h"

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace Winshipping::Ps4::Transport {

inline constexpr std::uint32_t FrameMagic = WINSHIPPING_PS4_FRAME_MAGIC; // WSF1 in little-endian byte order.
inline constexpr std::uint16_t FrameVersion = WINSHIPPING_PS4_FRAME_VERSION;
inline constexpr std::uint16_t MaximumViewportDimension = WINSHIPPING_PS4_FRAME_MAXIMUM_VIEWPORT_DIMENSION;
inline constexpr std::size_t MaximumBoxes = WINSHIPPING_PS4_FRAME_MAXIMUM_BOXES;

using FrameHeader = WinshippingPs4FrameHeader;
using BoxCoordinates = WinshippingPs4BoxCoordinates;
using Frame = WinshippingPs4Frame;

static_assert(std::is_standard_layout_v<Frame> && std::is_trivially_copyable_v<Frame>);

enum class FrameError {
    None = WINSHIPPING_PS4_FRAME_NONE,
    Length = WINSHIPPING_PS4_FRAME_LENGTH,
    Format = WINSHIPPING_PS4_FRAME_FORMAT,
    Sequence = WINSHIPPING_PS4_FRAME_SEQUENCE,
    Viewport = WINSHIPPING_PS4_FRAME_VIEWPORT,
    Count = WINSHIPPING_PS4_FRAME_COUNT,
    Box = WINSHIPPING_PS4_FRAME_BOX,
    Padding = WINSHIPPING_PS4_FRAME_PADDING
};

FrameError validateFrame(const Frame& frame, std::uint64_t lastSequence = 0);
bool makeFrame(Frame& output, std::uint64_t sequence, std::uint16_t viewportWidth, std::uint16_t viewportHeight, const BoxCoordinates* boxes, std::size_t count);
FrameError decodeFrame(const void* data, std::size_t length, Frame& output, std::uint64_t lastSequence = 0);

}
