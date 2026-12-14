#include "platform/linux/agent/Transport.hpp"
#include "platform/ps4/agent/CommandWire.hpp"

#include <sys/poll.h>
#include <sys/socket.h>

#include <atomic>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <unistd.h>

namespace Winshipping::Linux::Agent {
namespace {

namespace Wire = Winshipping::Ps4::Agent;
std::atomic<bool> running{};
std::atomic<int> listenerSocket{-1};
pthread_t worker{};
bool workerStarted{};

void afterForkInChild() {
    workerStarted = false;
    running.store(false, std::memory_order_relaxed);
    const int socket = listenerSocket.exchange(-1, std::memory_order_relaxed);
    if (socket >= 0) close(socket);
}

bool targetName(const char* name, std::size_t length) {
    constexpr char game[] = "FortniteClient-Win64-Shipping.exe";
    constexpr char eosGame[] = "FortniteClient-Win64-Shipping_EAC_EOS.exe";
    return (length == sizeof(game) - 1 && std::memcmp(name, game, sizeof(game) - 1) == 0) || (length == sizeof(eosGame) - 1 && std::memcmp(name, eosGame, sizeof(eosGame) - 1) == 0);
}

bool targetProcess() {
    std::FILE* file = std::fopen("/proc/self/cmdline", "rb");
    if (!file) return false;
    char arguments[8192]{};
    const std::size_t size = std::fread(arguments, 1, sizeof(arguments), file);
    std::fclose(file);
    for (std::size_t begin = 0; begin < size;) {
        const std::size_t length = strnlen(arguments + begin, size - begin);
        const char* name = arguments + begin;
        for (std::size_t index = 0; index < length; ++index) { if (arguments[begin + index] == '/' || arguments[begin + index] == '\\') name = arguments + begin + index + 1; }
        if (targetName(name, length - static_cast<std::size_t>(name - arguments - begin))) return true;
        begin += length + 1;
    }
    return false;
}

void serve(int socket) {
    ucred peer{};
    socklen_t length = sizeof(peer);
    if (getsockopt(socket, SOL_SOCKET, SO_PEERCRED, &peer, &length) || length != sizeof(peer) || (peer.uid != geteuid() && peer.uid != 0)) return;
    std::uint64_t previousSequence{};
    while (running.load(std::memory_order_relaxed)) {
        Wire::Command command{};
        if (!readExact(socket, &command, sizeof(command)) || !Wire::validCommand(command, previousSequence)) break;
        previousSequence = command.sequence;
        Wire::Reply reply{};
        reply.call = command.call;
        reply.sequence = command.sequence;
        reply.status = command.call == Wire::CallId::Ping ? Wire::CallStatus::Ok : Wire::CallStatus::Unsupported;
        if (!writeExact(socket, &reply, sizeof(reply))) break;
    }
}

void* server(void*) {
    const int listener = listen(getpid());
    if (listener < 0 && std::getenv("WINSHIPPING_AGENT_DEBUG")) std::fprintf(stderr, "winshipping agent listen failed: errno=%d\n", errno);
    if (listener < 0) return nullptr;
    listenerSocket.store(listener, std::memory_order_relaxed);
    while (running.load(std::memory_order_relaxed)) {
        pollfd descriptor{listener, POLLIN, 0};
        const int ready = poll(&descriptor, 1, 100);
        if (ready <= 0) continue;
        const int accepted = accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
        if (accepted < 0) continue;
        const timeval timeout{0, 250000};
        setsockopt(accepted, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(accepted, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        serve(accepted);
        close(accepted);
    }
    listenerSocket.store(-1, std::memory_order_relaxed);
    close(listener);
    return nullptr;
}

__attribute__((constructor)) void start() {
    const bool target = targetProcess();
    if (std::getenv("WINSHIPPING_AGENT_DEBUG")) std::fprintf(stderr, "winshipping agent target=%d pid=%ld\n", target, static_cast<long>(getpid()));
    if (!target) return;
    pthread_atfork(nullptr, nullptr, afterForkInChild);
    running.store(true, std::memory_order_relaxed);
    const int error = pthread_create(&worker, nullptr, server, nullptr);
    workerStarted = error == 0;
    if (std::getenv("WINSHIPPING_AGENT_DEBUG")) std::fprintf(stderr, "winshipping agent worker=%d error=%d\n", workerStarted, error);
    if (!workerStarted) running.store(false, std::memory_order_relaxed);
}

__attribute__((destructor)) void stop() {
    if (!workerStarted) return;
    running.store(false, std::memory_order_relaxed);
    pthread_join(worker, nullptr);
}

}
}
