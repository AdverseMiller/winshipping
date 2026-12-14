#include "platform/ps4/transport/Frame.hpp"

#include <cstring>

namespace Winshipping::Ps4::Transport {

FrameError validateFrame(const Frame& frame, std::uint64_t lastSequence) {
    return static_cast<FrameError>(winshipping_ps4_validate_frame(&frame, lastSequence));
}

bool makeFrame(Frame& output, std::uint64_t sequence, std::uint16_t viewportWidth, std::uint16_t viewportHeight, const BoxCoordinates* boxes, std::size_t count) {
    if (count > MaximumBoxes || (count && !boxes)) return false;
    Frame candidate{};
    candidate.header = FrameHeader{sequence, FrameMagic, FrameVersion, static_cast<std::uint16_t>(sizeof(Frame)), viewportWidth, viewportHeight, static_cast<std::uint16_t>(count), 0};
    for (std::size_t index = 0; index < count; ++index) candidate.boxes[index] = boxes[index];
    if (validateFrame(candidate) != FrameError::None) return false;
    output = candidate;
    return true;
}

FrameError decodeFrame(const void* data, std::size_t length, Frame& output, std::uint64_t lastSequence) {
    if (!data || length != sizeof(Frame)) return FrameError::Length;
    Frame candidate{};
    std::memcpy(&candidate, data, sizeof(candidate));
    const FrameError error = validateFrame(candidate, lastSequence);
    if (error == FrameError::None) output = candidate;
    return error;
}

}
