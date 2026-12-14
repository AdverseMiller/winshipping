#pragma once

#include "platform/ps4/game/RuntimeSession.hpp"
#include "platform/ps4/ipc/NativeLoopback.hpp"

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Game {

struct LoopbackSocketOps {
    void* context{};
    std::int32_t (*connect)(void*, std::uint16_t){};
    void (*close)(void*, std::int32_t){};
    std::int32_t (*writeSome)(void*, std::int32_t, const void*, std::size_t){};
};

class LoopbackFrameSink {
  public:
    explicit LoopbackFrameSink(LoopbackSocketOps ops, std::uint16_t port = Ipc::OverlayPort) : ops_(ops), port_(port) {}
    ~LoopbackFrameSink();
    LoopbackFrameSink(const LoopbackFrameSink&) = delete;
    LoopbackFrameSink& operator=(const LoopbackFrameSink&) = delete;
    LoopbackFrameSink(LoopbackFrameSink&&) = delete;
    LoopbackFrameSink& operator=(LoopbackFrameSink&&) = delete;

    RuntimeFrameSink callbacks();
    bool connected() const { return socket_ >= 0; }

  private:
    bool open(OverlayViewport viewport);
    bool present(const std::uint8_t* bytes, std::size_t length);
    void close();
    static bool openCallback(void* context, OverlayViewport viewport);
    static bool presentCallback(void* context, const std::uint8_t* bytes, std::size_t length);
    static void closeCallback(void* context);
    static std::int32_t writeCallback(void* context, const void* bytes, std::size_t length);

    LoopbackSocketOps ops_{};
    std::uint16_t port_{};
    std::int32_t socket_{-1};
    OverlayViewport viewport_{};
    std::uint64_t lastSequence_{};
};

LoopbackSocketOps makeNativeLoopbackSocketOps();

}
