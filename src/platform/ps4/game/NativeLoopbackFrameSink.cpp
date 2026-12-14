#include "platform/ps4/game/LoopbackFrameSink.hpp"

namespace Winshipping::Ps4::Game {
namespace {

std::int32_t connectNative(void*, std::uint16_t port) { return Ipc::connectToLoopback(port); }

void closeNative(void*, std::int32_t socket) { Ipc::closeSocket(socket); }

std::int32_t writeNative(void*, std::int32_t socket, const void* bytes, std::size_t length) { return Ipc::socketWriteSome(&socket, bytes, length); }

}

LoopbackSocketOps makeNativeLoopbackSocketOps() { return {nullptr, connectNative, closeNative, writeNative}; }

}
