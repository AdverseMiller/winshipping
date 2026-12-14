#include "platform/linux/memory/LinuxProcessMemory.hpp"
#include "platform/linux/memory/MapProtocol.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <linux/memfd.h>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace Winshipping::Platform::Linux;
using namespace Winshipping::Platform::Linux::MapProtocol;

namespace {

constexpr std::uint64_t TestBase = 0x10000000;

bool valid(std::uint64_t address, std::uint64_t size, std::size_t capacity) {
    return address >= TestBase && address - TestBase <= capacity && size <= capacity - (address - TestBase);
}

int fakeHelper() {
    std::array<std::uint8_t, 128> memory{};
    for (std::size_t index = 0; index < memory.size(); ++index) memory[index] = static_cast<std::uint8_t>(index);
    const Reply ready{};
    if (!writeFull(SocketFd, &ready, sizeof(ready))) return 1;
    while (true) {
        Command request{};
        if (!readFull(SocketFd, &request, sizeof(request))) return 0;
        if (request.operation == Operation::Quit) return 0;
        if (request.operation == Operation::Read || request.operation == Operation::Write) {
            std::vector<std::uint8_t> payload(static_cast<std::size_t>(request.size));
            if (request.operation == Operation::Write && !readFull(SocketFd, payload.data(), payload.size())) return 1;
            const bool allowed = valid(request.address, request.size, memory.size());
            if (allowed && request.operation == Operation::Read) std::memcpy(payload.data(), memory.data() + request.address - TestBase, payload.size());
            if (allowed && request.operation == Operation::Write) std::memcpy(memory.data() + request.address - TestBase, payload.data(), payload.size());
            const Reply response{allowed ? 0 : -EFAULT, 1, allowed ? request.size : 0};
            if (!writeFull(SocketFd, &response, sizeof(response))) return 1;
            if (allowed && request.operation == Operation::Read && !writeFull(SocketFd, payload.data(), payload.size())) return 1;
            continue;
        }
        if (request.operation == Operation::ReadBatch) {
            std::vector<Span> spans(request.count);
            if (!readFull(SocketFd, spans.data(), spans.size() * sizeof(Span))) return 1;
            std::vector<std::uint8_t> payload;
            bool allowed = true;
            for (const Span& span : spans) {
                if (!valid(span.address, span.size, memory.size())) { allowed = false; break; }
                payload.insert(payload.end(), memory.begin() + static_cast<std::ptrdiff_t>(span.address - TestBase), memory.begin() + static_cast<std::ptrdiff_t>(span.address - TestBase + span.size));
            }
            const Reply response{allowed ? 0 : -EFAULT, request.count, allowed ? payload.size() : 0};
            if (!writeFull(SocketFd, &response, sizeof(response))) return 1;
            if (allowed && !writeFull(SocketFd, payload.data(), payload.size())) return 1;
            continue;
        }
        return 2;
    }
}

void testWinePeDiscovery() {
    constexpr std::size_t pageSize = 4096;
    const int memfd = static_cast<int>(syscall(SYS_memfd_create, "wine-mapping", MFD_CLOEXEC));
    assert(memfd >= 0 && ftruncate(memfd, static_cast<off_t>(pageSize * 2)) == 0);
    void* loaded = mmap(nullptr, pageSize * 2, PROT_READ | PROT_EXEC, MAP_SHARED, memfd, 0);
    assert(loaded != MAP_FAILED && mprotect(loaded, pageSize, PROT_READ) == 0);

    char path[] = "/tmp/winshipping-pe-XXXXXX";
    const int file = mkstemp(path);
    assert(file >= 0);
    std::array<std::uint8_t, pageSize> header{};
    header[0] = 'M';
    header[1] = 'Z';
    const std::uint32_t peOffset = 0x80;
    const std::uint16_t peMagic = 0x20B;
    const std::uint64_t preferred = reinterpret_cast<std::uint64_t>(loaded);
    std::memcpy(header.data() + 0x3C, &peOffset, sizeof(peOffset));
    std::memcpy(header.data() + peOffset, "PE\0\0", 4);
    std::memcpy(header.data() + peOffset + 24, &peMagic, sizeof(peMagic));
    std::memcpy(header.data() + peOffset + 24 + 24, &preferred, sizeof(preferred));
    assert(write(file, header.data(), header.size()) == static_cast<ssize_t>(header.size()));
    void* rawFile = mmap(nullptr, pageSize, PROT_READ, MAP_PRIVATE, file, 0);
    assert(rawFile != MAP_FAILED);

    std::string error;
    const auto candidates = findPeImageCandidates(getpid(), path, &error);
    assert(error.empty() && !candidates.empty() && candidates.front() == preferred);
    assert(findPeImageBase(getpid(), path) == preferred);
    assert(candidates.front() != reinterpret_cast<std::uint64_t>(rawFile));
    assert(munmap(loaded, pageSize * 2) == 0);
    assert(findPeImageCandidates(getpid(), path, &error).empty());
    assert(error.find("loaded PE image mapping not found") != std::string::npos);
    assert(munmap(rawFile, pageSize) == 0);
    close(memfd);
    close(file);
    unlink(path);

    assert(findPeImageCandidates(99999999, path, &error).empty());
    assert(error.find("cannot read /proc/99999999/maps") != std::string::npos);
}

}

int main(int argc, char** argv) {
    if (argc == 2) return fakeHelper();
    testWinePeDiscovery();
    const auto targets = findTargetPids(argv[0]);
    assert(std::find(targets.begin(), targets.end(), getpid()) != targets.end());

    std::string error;
    auto memory = LinuxProcessMemory::attach(getpid(), argv[0], error);
    assert(memory && error.empty() && memory->attached() && memory->pid() == getpid());
    std::array<std::uint8_t, 4> first{};
    assert(memory->read(TestBase + 10, MutableBytes(first)) == 0);
    assert((first == std::array<std::uint8_t, 4>{10, 11, 12, 13}));
    assert(memory->read(TestBase + 200, MutableBytes(first)) == -1);
    assert(memory->attached());

    const std::array<std::uint8_t, 3> replacement{90, 91, 92};
    assert(memory->write(TestBase + 30, ConstBytes(replacement)) == 0);
    std::array<std::uint8_t, 3> changed{};
    assert(memory->read(TestBase + 30, MutableBytes(changed)) == 0);
    assert(changed == replacement);

    std::array<std::uint8_t, 2> left{}, right{};
    std::array<ReadRequest, 2> requests{{{TestBase + 30, MutableBytes(left)}, {TestBase + 80, MutableBytes(right)}}};
    assert(memory->readBatch(MutableReadRequests(requests)) == 0);
    assert((left == std::array<std::uint8_t, 2>{90, 91}));
    assert((right == std::array<std::uint8_t, 2>{80, 81}));
    requests[1].address = TestBase + 200;
    assert(memory->readBatch(MutableReadRequests(requests)) == -1);
    assert(memory->attached());
    requests[1].address = TestBase + 80;
    assert(memory->readBatch(MutableReadRequests(requests)) == 0);
    memory->detach();
    assert(!memory->attached());
    errno = 0;
    assert(waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD);

    const pid_t subject = fork();
    assert(subject >= 0);
    if (!subject) { pause(); _exit(0); }
    auto observed = LinuxProcessMemory::attach(subject, argv[0], error);
    assert(observed && observed->attached());
    kill(subject, SIGTERM);
    assert(waitpid(subject, nullptr, 0) == subject);
    assert(!observed->attached());
    observed->detach();
    return 0;
}
