#pragma once

#include "platform/ps4/game/RuntimeSession.hpp"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace Winshipping::Ps4::Game {

struct MailboxFrame {
    std::vector<std::uint8_t> bytes;
    OverlayViewport viewport{};
    std::uint64_t generation{};
};

class LatestFrameMailbox {
  public:
    RuntimeFrameSink callbacks();
    void reset();
    bool take(MailboxFrame& frame);
    std::uint64_t generation() const;
    std::uint64_t droppedFrames() const;

  private:
    bool open(OverlayViewport viewport);
    bool present(const std::uint8_t* bytes, std::size_t length);
    void close();
    static bool openCallback(void* context, OverlayViewport viewport);
    static bool presentCallback(void* context, const std::uint8_t* bytes, std::size_t length);
    static void closeCallback(void* context);

    mutable std::mutex mutex_;
    std::vector<std::uint8_t> pending_;
    OverlayViewport viewport_{};
    std::uint64_t generation_{};
    std::uint64_t lastSequence_{};
    std::uint64_t droppedFrames_{};
    bool open_{};
    bool pendingValid_{};
};

}
