#pragma once

#include <cstddef>
#include <cstdint>
#include <cerrno>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>

namespace Winshipping::Platform::Linux::MapProtocol {

inline constexpr int SocketFd = 3;
inline constexpr std::size_t MaxTransfer = 8 * 1024 * 1024;
inline constexpr std::size_t MaxBatchEntries = 4096;

enum class Operation : std::uint32_t { Read = 1, Write = 2, ReadBatch = 3, Quit = 4 };

struct Command {
    Operation operation{};
    std::uint32_t count{};
    std::uint64_t address{};
    std::uint64_t size{};
};

struct Span {
    std::uint64_t address{};
    std::uint64_t size{};
};

struct Reply {
    std::int32_t status{};
    std::uint32_t count{};
    std::uint64_t size{};
};

inline bool ready(int fd, short events) {
    pollfd descriptor{fd, events, 0};
    int result = 0;
    do { result = poll(&descriptor, 1, 5000); } while (result < 0 && errno == EINTR);
    return result > 0 && !(descriptor.revents & POLLNVAL);
}

inline bool readFull(int fd, void* data, std::size_t size) {
    auto* bytes = static_cast<std::uint8_t*>(data);
    while (size) {
        if (!ready(fd, POLLIN)) return false;
        const ssize_t result = ::read(fd, bytes, size);
        if (result < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (result <= 0) return false;
        bytes += result;
        size -= static_cast<std::size_t>(result);
    }
    return true;
}

inline bool writeFull(int fd, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    while (size) {
        if (!ready(fd, POLLOUT)) return false;
        sigset_t blocked, previous, pending;
        sigemptyset(&blocked);
        sigaddset(&blocked, SIGPIPE);
        if (pthread_sigmask(SIG_BLOCK, &blocked, &previous) != 0) return false;
        sigpending(&pending);
        const bool alreadyPending = sigismember(&pending, SIGPIPE) == 1;
        const ssize_t result = ::write(fd, bytes, size);
        const int writeError = errno;
        if (result < 0 && writeError == EPIPE && !alreadyPending) {
            const timespec zero{};
            sigtimedwait(&blocked, nullptr, &zero);
        }
        pthread_sigmask(SIG_SETMASK, &previous, nullptr);
        if (result < 0 && (writeError == EINTR || writeError == EAGAIN)) continue;
        if (result <= 0) return false;
        bytes += result;
        size -= static_cast<std::size_t>(result);
    }
    return true;
}

}
