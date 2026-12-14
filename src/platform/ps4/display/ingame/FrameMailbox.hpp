#pragma once

#include "overlay/OverlayPrimitives.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace Winshipping::Ps4::Ingame {

struct FrameSnapshot {
    std::shared_ptr<const std::vector<std::uint8_t>> frame;
    OverlayViewport viewport{};
    std::uint64_t generation{};
    std::uint64_t revision{};
    bool active{};
};

class FrameMailbox {
  public:
    bool open(OverlayViewport viewport);
    bool publish(const std::uint8_t* bytes, std::size_t length);
    void close();
    // A failed try-lock means the flip must skip composition, not reuse an older snapshot.
    bool trySnapshot(FrameSnapshot& output) const;

  private:
    mutable std::mutex mutex_;
    FrameSnapshot latest_;
    std::uint64_t lastWireSequence_{};
    std::uint64_t generation_{};
    std::uint64_t revision_{};
};

}
