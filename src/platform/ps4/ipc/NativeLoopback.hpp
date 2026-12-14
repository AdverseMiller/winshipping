#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ipc {

inline constexpr std::uint16_t OverlayPort = 35679;

std::int32_t listenOnLoopback(std::uint16_t port);
std::int32_t connectToLoopback(std::uint16_t port);
std::int32_t acceptOnLoopback(std::int32_t listener, std::int32_t* timeoutError = nullptr);
void closeSocket(std::int32_t socket);
void shutdownSocket(std::int32_t socket);
std::int32_t socketWriteSome(void* socket, const void* bytes, std::size_t count);
std::int32_t socketReadSome(void* socket, void* bytes, std::size_t count);

}
