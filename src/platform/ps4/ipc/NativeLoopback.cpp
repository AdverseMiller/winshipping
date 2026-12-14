#include "platform/ps4/ipc/NativeLoopback.hpp"

#include <orbis/Net.h>

#include <sys/socket.h>
#include <sys/time.h>

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ipc {
namespace {

struct IPv4Address {
    std::uint8_t length;
    std::uint8_t family;
    std::uint16_t port;
    std::uint32_t address;
    std::uint8_t padding[8];
};

static_assert(sizeof(IPv4Address) == sizeof(OrbisNetSockaddr));

IPv4Address loopback(std::uint16_t port) {
    IPv4Address result{};
    result.length = sizeof(result);
    result.family = ORBIS_NET_AF_INET;
    result.port = sceNetHtons(port);
    result.address = sceNetHtonl(0x7F000001U);
    return result;
}

bool setTimeouts(OrbisNetId socket) {
    const timeval timeout{0, 500000};
    return sceNetSetsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 && sceNetSetsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0;
}

}

std::int32_t listenOnLoopback(std::uint16_t port) {
    if (!port) return -1;
    const OrbisNetId socket = sceNetSocket("winshipping-rx", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_STREAM, 0);
    if (socket < 0) return -1;
    const std::int32_t reuse = 1;
    const IPv4Address address = loopback(port);
    if (sceNetSetsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != 0 || !setTimeouts(socket) || sceNetBind(socket, reinterpret_cast<const OrbisNetSockaddr*>(&address), sizeof(address)) != 0 || sceNetListen(socket, 1) != 0) { sceNetSocketClose(socket); return -1; }
    return socket;
}

std::int32_t connectToLoopback(std::uint16_t port) {
    if (!port) return -1;
    const OrbisNetId socket = sceNetSocket("winshipping-tx", ORBIS_NET_AF_INET, ORBIS_NET_SOCK_STREAM, 0);
    if (socket < 0) return -1;
    const IPv4Address address = loopback(port);
    if (!setTimeouts(socket) || sceNetConnect(socket, reinterpret_cast<const OrbisNetSockaddr*>(&address), sizeof(address)) != 0) { sceNetSocketClose(socket); return -1; }
    return socket;
}

std::int32_t acceptOnLoopback(std::int32_t listener, std::int32_t* timeoutError) {
    if (listener < 0) return -1;
    const OrbisNetId socket = sceNetAccept(listener, nullptr, nullptr);
    if (socket < 0) return -1;
    if (!setTimeouts(socket) && timeoutError) *timeoutError = 1;
    return socket;
}

void closeSocket(std::int32_t socket) { if (socket >= 0) sceNetSocketClose(socket); }
void shutdownSocket(std::int32_t socket) { if (socket >= 0) sceNetShutdown(socket, SHUT_RDWR); }

std::int32_t socketWriteSome(void* socket, const void* bytes, std::size_t count) {
    if (!socket || !bytes || !count || count > 65536) return -1;
    return sceNetSend(*static_cast<OrbisNetId*>(socket), bytes, count, 0);
}

std::int32_t socketReadSome(void* socket, void* bytes, std::size_t count) {
    if (!socket || !bytes || !count || count > 65536) return -1;
    return sceNetRecv(*static_cast<OrbisNetId*>(socket), bytes, count, 0);
}

}
