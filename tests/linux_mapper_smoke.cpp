#include "platform/linux/memory/LinuxProcessMemory.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

volatile std::uint64_t privateData = 0x1111222233334444ULL;

struct Addresses {
    std::uint64_t privateData{};
    std::uint64_t anonymous{};
    std::uint64_t freshAnonymous{};
    std::uint64_t splitAnonymous{};
    std::uint64_t privateFile{};
};

constexpr std::uint64_t ExpectedData = 0x5555666677778888ULL;
constexpr std::uint64_t ExpectedAnonymous = 0x9999AAAABBBBCCCCULL;
constexpr std::uint64_t ExpectedFreshAnonymous = 0xAABBCCDDEEFF0123ULL;
constexpr std::uint64_t ExpectedSplitAnonymous = 0x2233445566778899ULL;
constexpr std::uint64_t ExpectedFileInitial = 0x123456789ABCDEF0ULL;
constexpr std::uint64_t ExpectedPrivateFile = 0xDDDDEEEEFFFF0001ULL;

int victim(int addressFd, int controlFd) {
    char path[] = "/tmp/winshipping-map-smoke-XXXXXX";
    const int file = mkstemp(path);
    if (file < 0) return 2;
    unlink(path);
    if (ftruncate(file, 4096) != 0) return 2;
    if (pwrite(file, &ExpectedFileInitial, sizeof(ExpectedFileInitial), 0) != sizeof(ExpectedFileInitial)) return 2;
    void* privatePage = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE, file, 0);
    void* anonymousPage = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    void* freshAnonymousPage = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    void* splitAnonymousPage = mmap(nullptr, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    close(file);
    if (privatePage == MAP_FAILED || anonymousPage == MAP_FAILED || freshAnonymousPage == MAP_FAILED || splitAnonymousPage == MAP_FAILED) return 2;
    privateData = ExpectedData;
    *static_cast<std::uint64_t*>(anonymousPage) = ExpectedAnonymous;
    *static_cast<std::uint64_t*>(splitAnonymousPage) = ExpectedSplitAnonymous;
    const Addresses addresses{reinterpret_cast<std::uint64_t>(&privateData), reinterpret_cast<std::uint64_t>(anonymousPage), reinterpret_cast<std::uint64_t>(freshAnonymousPage), reinterpret_cast<std::uint64_t>(splitAnonymousPage), reinterpret_cast<std::uint64_t>(privatePage)};
    if (write(addressFd, &addresses, sizeof(addresses)) != sizeof(addresses)) return 2;
    char command{};
    if (read(controlFd, &command, 1) != 1 || command != 's' || mprotect(static_cast<char*>(splitAnonymousPage) + 4096, 4096, PROT_READ) != 0) return 2;
    if (write(addressFd, &command, 1) != 1) return 2;
    if (read(controlFd, &command, 1) != 1 || command != 'm' || mprotect(static_cast<char*>(splitAnonymousPage) + 4096, 4096, PROT_READ | PROT_WRITE) != 0) return 2;
    if (write(addressFd, &command, 1) != 1) return 2;
    if (read(controlFd, &command, 1) != 1 || command != 'w') return 2;
    *static_cast<std::uint64_t*>(freshAnonymousPage) = ExpectedFreshAnonymous;
    *static_cast<std::uint64_t*>(privatePage) = ExpectedPrivateFile;
    if (write(addressFd, &command, 1) != 1) return 2;
    close(controlFd);
    close(addressFd);
    for (;;) pause();
}

}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    int pipeFds[2]{}, controlFds[2]{};
    if (pipe(pipeFds) != 0 || pipe(controlFds) != 0) return 2;
    const pid_t child = fork();
    if (child == 0) { close(pipeFds[0]); close(controlFds[1]); return victim(pipeFds[1], controlFds[0]); }
    close(pipeFds[1]);
    close(controlFds[0]);
    Addresses addresses{};
    if (child < 0 || read(pipeFds[0], &addresses, sizeof(addresses)) != sizeof(addresses)) { if (child > 0) { kill(child, SIGTERM); waitpid(child, nullptr, 0); } return 2; }
    std::string error;
    auto memory = Winshipping::Platform::Linux::LinuxProcessMemory::attach(child, argv[1], error);
    if (!memory) { std::fprintf(stderr, "mapper attach: %s\n", error.c_str()); kill(child, SIGTERM); waitpid(child, nullptr, 0); return 2; }
    std::array<std::uint64_t, 5> values{};
    std::vector<ReadRequest> requests{{addresses.privateData, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[0]), sizeof(values[0]))}, {addresses.anonymous, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[1]), sizeof(values[1]))}, {addresses.freshAnonymous, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[2]), sizeof(values[2]))}, {addresses.splitAnonymous, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[3]), sizeof(values[3]))}, {addresses.privateFile, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[4]), sizeof(values[4]))}};
    const bool initialPassed = memory->readBatch(MutableReadRequests(requests)) == 0 && values[0] == ExpectedData && values[1] == ExpectedAnonymous && values[2] == 0 && values[3] == ExpectedSplitAnonymous && values[4] == ExpectedFileInitial;
    const auto changeMapping = [&](char change) {
        if (write(controlFds[1], &change, 1) != 1 || read(pipeFds[0], &change, 1) != 1) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1200));
        return memory->read(addresses.splitAnonymous, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[3]), sizeof(values[3]))) == 0 && values[3] == ExpectedSplitAnonymous;
    };
    const bool splitPassed = initialPassed && changeMapping('s');
    const bool mergePassed = splitPassed && changeMapping('m');
    char command = 'w';
    const bool mutationPassed = mergePassed && write(controlFds[1], &command, 1) == 1 && read(pipeFds[0], &command, 1) == 1 && memory->read(addresses.freshAnonymous, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[2]), sizeof(values[2]))) == 0 && memory->read(addresses.privateFile, MutableBytes(reinterpret_cast<std::uint8_t*>(&values[4]), sizeof(values[4]))) == 0 && values[2] == ExpectedFreshAnonymous && values[4] == ExpectedPrivateFile;
    memory->detach();
    close(controlFds[1]);
    close(pipeFds[0]);
    kill(child, SIGTERM);
    waitpid(child, nullptr, 0);
    if (!initialPassed || !splitPassed || !mergePassed || !mutationPassed) { std::fprintf(stderr, "mapper stages: initial=%d split=%d merge=%d mutation=%d values=%llx,%llx,%llx,%llx,%llx\n", initialPassed, splitPassed, mergePassed, mutationPassed, static_cast<unsigned long long>(values[0]), static_cast<unsigned long long>(values[1]), static_cast<unsigned long long>(values[2]), static_cast<unsigned long long>(values[3]), static_cast<unsigned long long>(values[4])); return 1; }
    std::puts("Linux mapper smoke passed: private PE data, anonymous first writes, VMA split/merge, and live private file writes");
    return 0;
}
