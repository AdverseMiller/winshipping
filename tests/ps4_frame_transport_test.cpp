#include "platform/ps4/transport/Frame.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

using Winshipping::Ps4::Transport::BoxCoordinates;
using Winshipping::Ps4::Transport::Frame;
using Winshipping::Ps4::Transport::FrameError;
using Winshipping::Ps4::Transport::MaximumBoxes;
using Winshipping::Ps4::Transport::decodeFrame;
using Winshipping::Ps4::Transport::makeFrame;
using Winshipping::Ps4::Transport::validateFrame;

int main() {
    const std::array<BoxCoordinates, 2> boxes{{{0, 0, 1920, 1080}, {853, 439, 225, 445}}};
    Frame frame{};
    assert(makeFrame(frame, 7, 1920, 1080, boxes.data(), boxes.size()));
    assert(frame.header.boxCount == 2 && frame.header.sequence == 7 && validateFrame(frame, 6) == FrameError::None);
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&frame);
    assert(bytes[8] == 'W' && bytes[9] == 'S' && bytes[10] == 'F' && bytes[11] == '1');
    Frame decoded{};
    assert(decodeFrame(bytes, sizeof(frame), decoded, 6) == FrameError::None && decoded.header.sequence == 7 && decoded.boxes[1].x == 853);
    assert(decodeFrame(bytes, sizeof(frame), decoded, 7) == FrameError::Sequence);
    assert(decodeFrame(bytes, sizeof(frame) - 1, decoded) == FrameError::Length);
    assert(decodeFrame(nullptr, sizeof(frame), decoded) == FrameError::Length);

    Frame bad = frame;
    bad.header.magic ^= 1;
    assert(validateFrame(bad) == FrameError::Format);
    bad = frame;
    ++bad.header.version;
    assert(validateFrame(bad) == FrameError::Format);
    bad = frame;
    --bad.header.frameBytes;
    assert(validateFrame(bad) == FrameError::Format);
    bad = frame;
    bad.header.reserved = 1;
    assert(validateFrame(bad) == FrameError::Format);
    bad = frame;
    bad.header.boxCount = static_cast<std::uint16_t>(MaximumBoxes + 1);
    assert(validateFrame(bad) == FrameError::Count);
    bad = frame;
    bad.header.viewportWidth = 0;
    assert(validateFrame(bad) == FrameError::Viewport);
    bad = frame;
    bad.header.viewportWidth = 8193;
    assert(validateFrame(bad) == FrameError::Viewport);
    bad = frame;
    bad.boxes[1].x = 1800;
    assert(validateFrame(bad) == FrameError::Box);
    bad = frame;
    bad.boxes[1].width = 0;
    assert(validateFrame(bad) == FrameError::Box);
    bad = frame;
    bad.boxes[2].width = 1;
    assert(validateFrame(bad) == FrameError::Padding);

    Frame unchanged = frame;
    assert(!makeFrame(unchanged, 0, 1920, 1080, boxes.data(), boxes.size()) && unchanged.header.sequence == 7);
    assert(!makeFrame(unchanged, 8, 1920, 1080, nullptr, 1) && unchanged.header.sequence == 7);
    assert(!makeFrame(unchanged, 8, 1920, 1080, boxes.data(), MaximumBoxes + 1) && unchanged.header.sequence == 7);
    assert(decodeFrame(&bad, sizeof(bad), unchanged) == FrameError::Padding && unchanged.header.sequence == 7);

    std::array<BoxCoordinates, MaximumBoxes> full{};
    for (BoxCoordinates& box : full) box = BoxCoordinates{1919, 1079, 1, 1};
    assert(makeFrame(frame, 8, 1920, 1080, full.data(), full.size()) && frame.header.boxCount == MaximumBoxes && validateFrame(frame, 7) == FrameError::None);
    assert(makeFrame(frame, 9, 1920, 1080, nullptr, 0) && frame.header.boxCount == 0 && validateFrame(frame, 8) == FrameError::None);
    std::cout << "PS4 frame transport tests passed\n";
}
