#include "platform/ps4/DebugTransport.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace Winshipping::Ps4 {
namespace {

constexpr std::uint32_t PacketMagic = 0xFFAABBCC;
constexpr std::uint32_t Success = 0x80000000;
constexpr std::uint32_t ProcessList = 0xBDAA0001;
constexpr std::uint32_t ProcessRead = 0xBDAA0002;
constexpr std::uint32_t ProcessMaps = 0xBDAA0004;
constexpr std::uint32_t ProcessInfoCommand = 0xBDAA000A;
constexpr std::uint32_t ForegroundApp = 0xBDDD0006;
constexpr std::size_t MaximumReadBytes = 0x100000;

std::string stringField(const std::uint8_t* data, std::size_t size) {
    const auto* end = static_cast<const std::uint8_t*>(std::memchr(data, 0, size));
    return std::string(reinterpret_cast<const char*>(data), reinterpret_cast<const char*>(end ? end : data + size));
}

template <typename T> T numberField(const std::uint8_t* data) {
    T value{};
    std::memcpy(&value, data, sizeof(value));
    return value;
}

}

DebugTransport::~DebugTransport() { closeSocket(); }

void DebugTransport::closeSocket() {
    if (socket_ < 0) return;
    ::close(socket_);
    socket_ = -1;
}

void DebugTransport::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    closeSocket();
}

bool DebugTransport::connectTo(const std::string& host, std::uint16_t port, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    error.clear();
    closeSocket();
    if (host.empty() || !port) { error = "PS4 host and port are required"; return false; }
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* addresses{};
    const std::string service = std::to_string(port);
    const int resolved = ::getaddrinfo(host.c_str(), service.c_str(), &hints, &addresses);
    if (resolved != 0) { error = std::string("could not resolve PS4 host: ") + ::gai_strerror(resolved); return false; }
    for (const addrinfo* address = addresses; address; address = address->ai_next) {
        const int descriptor = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (descriptor < 0) continue;
        const int flags = ::fcntl(descriptor, F_GETFL, 0);
        if (flags < 0 || ::fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) < 0) { ::close(descriptor); continue; }
        int connected = ::connect(descriptor, address->ai_addr, address->ai_addrlen);
        if (connected < 0 && errno == EINPROGRESS) {
            pollfd pending{descriptor, POLLOUT, 0};
            int socketError{};
            socklen_t length = sizeof(socketError);
            connected = ::poll(&pending, 1, 5000) > 0 && ::getsockopt(descriptor, SOL_SOCKET, SO_ERROR, &socketError, &length) == 0 && socketError == 0 ? 0 : -1;
        }
        if (connected < 0 || ::fcntl(descriptor, F_SETFL, flags) < 0) { ::close(descriptor); continue; }
        timeval timeout{15, 0};
        ::setsockopt(descriptor, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        ::setsockopt(descriptor, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        socket_ = descriptor;
        break;
    }
    ::freeaddrinfo(addresses);
    if (socket_ < 0) { error = "could not connect to ps4debug-NG"; return false; }
    return true;
}

bool DebugTransport::sendExact(const void* source, std::size_t size, std::string& error) {
    if (socket_ < 0) { error = "ps4debug-NG is disconnected"; return false; }
    const auto* cursor = static_cast<const std::uint8_t*>(source);
    while (size) {
        const ssize_t sent = ::send(socket_, cursor, size, MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) { error = std::string("ps4debug-NG send failed: ") + (sent < 0 ? std::strerror(errno) : "closed"); closeSocket(); return false; }
        cursor += sent;
        size -= static_cast<std::size_t>(sent);
    }
    return true;
}

bool DebugTransport::receiveExact(void* target, std::size_t size, std::string& error) {
    if (socket_ < 0) { error = "ps4debug-NG is disconnected"; return false; }
    auto* cursor = static_cast<std::uint8_t*>(target);
    while (size) {
        const ssize_t received = ::recv(socket_, cursor, size, 0);
        if (received < 0 && errno == EINTR) continue;
        if (received <= 0) { error = std::string("ps4debug-NG receive failed: ") + (received < 0 ? std::strerror(errno) : "closed"); closeSocket(); return false; }
        cursor += received;
        size -= static_cast<std::size_t>(received);
    }
    return true;
}

bool DebugTransport::request(std::uint32_t command, const void* body, std::uint32_t size, std::string& error) {
    const std::array<std::uint32_t, 3> header{PacketMagic, command, size};
    return sendExact(header.data(), sizeof(header), error) && (!size || sendExact(body, size, error));
}

bool DebugTransport::status(std::string& error) {
    std::uint32_t code{};
    if (!receiveExact(&code, sizeof(code), error)) return false;
    if (code != Success) { error = "ps4debug-NG returned status " + std::to_string(code); return false; }
    return true;
}

bool DebugTransport::foreground(ProcessInfo& process, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!request(ForegroundApp, nullptr, 0, error) || !status(error)) return false;
    std::array<std::uint8_t, 132> response{};
    if (!receiveExact(response.data(), response.size(), error)) return false;
    process = ProcessInfo{numberField<std::uint32_t>(response.data()), stringField(response.data() + 84, 40), stringField(response.data() + 4, 16), stringField(response.data() + 124, 8)};
    if (!process.pid) { error = "no foreground PS4 app"; return false; }
    return true;
}

bool DebugTransport::processInfo(std::uint32_t pid, ProcessInfo& process, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!request(ProcessInfoCommand, &pid, sizeof(pid), error) || !status(error)) return false;
    std::array<std::uint8_t, 188> response{};
    if (!receiveExact(response.data(), response.size(), error)) return false;
    if (numberField<std::uint32_t>(response.data()) != pid) { error = "ps4debug-NG returned a different process ID"; return false; }
    process = ProcessInfo{pid, stringField(response.data() + 4, 40), stringField(response.data() + 108, 16), {}};
    return true;
}

bool DebugTransport::processList(std::vector<ProcessInfo>& processes, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!request(ProcessList, nullptr, 0, error) || !status(error)) return false;
    std::uint32_t count{};
    if (!receiveExact(&count, sizeof(count), error)) return false;
    if (count > 4096) { error = "invalid PS4 process count"; closeSocket(); return false; }
    std::vector<std::uint8_t> data(static_cast<std::size_t>(count) * 36);
    if (!receiveExact(data.data(), data.size(), error)) return false;
    processes.clear();
    processes.reserve(count);
    for (std::size_t index = 0; index < data.size(); index += 36) processes.push_back(ProcessInfo{numberField<std::uint32_t>(data.data() + index + 32), stringField(data.data() + index, 32), {}, {}});
    return true;
}

bool DebugTransport::maps(std::uint32_t pid, std::vector<MemoryMap>& maps, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!request(ProcessMaps, &pid, sizeof(pid), error) || !status(error)) return false;
    std::uint32_t count{};
    if (!receiveExact(&count, sizeof(count), error)) return false;
    if (count > 65536) { error = "invalid PS4 map count"; closeSocket(); return false; }
    std::vector<std::uint8_t> data(static_cast<std::size_t>(count) * 58);
    if (!receiveExact(data.data(), data.size(), error)) return false;
    maps.clear();
    maps.reserve(count);
    for (std::size_t index = 0; index < data.size(); index += 58) {
        const auto* entry = data.data() + index;
        MemoryMap map{numberField<std::uint64_t>(entry + 32), numberField<std::uint64_t>(entry + 40), numberField<std::uint64_t>(entry + 48), numberField<std::uint16_t>(entry + 56), stringField(entry, 32)};
        if (map.begin < map.end) maps.push_back(std::move(map));
    }
    return true;
}

bool DebugTransport::read(std::uint32_t pid, std::uint64_t address, void* output, std::size_t size, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!output || !size || size > MaximumReadBytes || address > UINT64_MAX - size) { error = "invalid PS4 read range"; return false; }
    std::array<std::uint8_t, 16> body{};
    const std::uint32_t length = static_cast<std::uint32_t>(size);
    std::memcpy(body.data(), &pid, sizeof(pid));
    std::memcpy(body.data() + 4, &address, sizeof(address));
    std::memcpy(body.data() + 12, &length, sizeof(length));
    return request(ProcessRead, body.data(), body.size(), error) && status(error) && receiveExact(output, size, error);
}

}
