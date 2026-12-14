#include "platform/linux/agent/Transport.hpp"

#include <sys/socket.h>
#include <sys/un.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace Winshipping::Linux::Agent {
namespace {

socklen_t addressFor(pid_t pid, sockaddr_un& address) {
    address.sun_family = AF_UNIX;
    const int count = std::snprintf(address.sun_path + 1, sizeof(address.sun_path) - 1, "winshipping-agent.%ld", static_cast<long>(pid));
    if (count <= 0 || static_cast<std::size_t>(count) >= sizeof(address.sun_path) - 1) return 0;
    return static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + count);
}

int openSocket(long timeoutMicroseconds) {
    const int socket = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (socket < 0) return -1;
    const timeval timeout{0, timeoutMicroseconds};
    if (setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) || setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout))) { ::close(socket); return -1; }
    return socket;
}

}

int listen(pid_t pid) {
    sockaddr_un address{};
    const socklen_t size = addressFor(pid, address);
    if (!size) return -1;
    const int socket = openSocket(250000);
    if (socket < 0) return -1;
    if (::bind(socket, reinterpret_cast<const sockaddr*>(&address), size) || ::listen(socket, 4)) { ::close(socket); return -1; }
    return socket;
}

int connect(pid_t pid) {
    sockaddr_un address{};
    const socklen_t size = addressFor(pid, address);
    if (!size) return -1;
    const int socket = openSocket(50000);
    if (socket < 0) return -1;
    if (::connect(socket, reinterpret_cast<const sockaddr*>(&address), size)) { ::close(socket); return -1; }
    return socket;
}

bool readExact(int socket, void* bytes, std::size_t size) {
    auto* cursor = static_cast<unsigned char*>(bytes);
    while (size) {
        const ssize_t count = ::recv(socket, cursor, size, 0);
        if (count <= 0) { if (count < 0 && errno == EINTR) continue; return false; }
        cursor += count;
        size -= static_cast<std::size_t>(count);
    }
    return true;
}

bool writeExact(int socket, const void* bytes, std::size_t size) {
    const auto* cursor = static_cast<const unsigned char*>(bytes);
    while (size) {
        const ssize_t count = ::send(socket, cursor, size, MSG_NOSIGNAL);
        if (count <= 0) { if (count < 0 && errno == EINTR) continue; return false; }
        cursor += count;
        size -= static_cast<std::size_t>(count);
    }
    return true;
}

}
