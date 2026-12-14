#include "platform/linux/memory/MapProtocol.hpp"

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <csetjmp>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

namespace {

using namespace Winshipping::Platform::Linux::MapProtocol;

struct Mapping {
    std::uintptr_t start{};
    std::uintptr_t end{};
    bool readable{};
    bool writable{};
    bool fileBacked{};
};

std::map<std::uintptr_t, Mapping> mapped;
std::vector<Mapping> targetMaps;
std::chrono::steady_clock::time_point lastTargetRefresh{};
sigjmp_buf faultJump;
volatile sig_atomic_t copying = 0;
int mapFd = -1;
pid_t targetPid = 0;

void faultHandler(int signal) {
    if (copying) siglongjmp(faultJump, 1);
    _exit(128 + signal);
}

bool parseMapping(const char* line, Mapping& mapping) {
    unsigned long long start = 0, end = 0, offset = 0, inode = 0;
    char permission[8]{}, device[32]{};
    int pathIndex = 0;
    if (std::sscanf(line, "%llx-%llx %7s %llx %31s %llu %n", &start, &end, permission, &offset, device, &inode, &pathIndex) < 6) return false;
    mapping.start = static_cast<std::uintptr_t>(start);
    mapping.end = static_cast<std::uintptr_t>(end);
    mapping.readable = permission[0] == 'r';
    mapping.writable = permission[1] == 'w';
    mapping.fileBacked = line[pathIndex] == '/';
    return mapping.end > mapping.start;
}

bool refreshTargetMappings() {
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%ld/maps", static_cast<long>(targetPid));
    FILE* stream = std::fopen(path, "r");
    if (!stream) { targetMaps.clear(); return false; }
    std::vector<Mapping> latest;
    char line[8192];
    while (std::fgets(line, sizeof(line), stream)) {
        Mapping mapping{};
        if (parseMapping(line, mapping)) latest.push_back(mapping);
    }
    std::fclose(stream);
    targetMaps = std::move(latest);
    lastTargetRefresh = std::chrono::steady_clock::now();
    return !targetMaps.empty();
}

bool findTargetMapping(std::uintptr_t address, Mapping& mapping) {
    auto find = [&]() {
        const auto next = std::upper_bound(targetMaps.begin(), targetMaps.end(), address, [](std::uintptr_t value, const Mapping& region) { return value < region.start; });
        if (next == targetMaps.begin()) return false;
        const Mapping& candidate = *(next - 1);
        if (address >= candidate.end) return false;
        mapping = candidate;
        return true;
    };
    if (find()) return true;
    return refreshTargetMappings() && find();
}

bool inspectSelfMapping(std::uintptr_t address, Mapping& mapping) {
    FILE* stream = std::fopen("/proc/self/maps", "r");
    if (!stream) return false;
    char line[8192];
    bool found = false;
    while (std::fgets(line, sizeof(line), stream)) {
        Mapping candidate{};
        if (!parseMapping(line, candidate) || address < candidate.start || address >= candidate.end) continue;
        mapping = candidate;
        found = true;
        break;
    }
    std::fclose(stream);
    return found;
}

bool overlapsOwnMapping(const Mapping& target) {
    FILE* stream = std::fopen("/proc/self/maps", "r");
    if (!stream) return true;
    char line[8192];
    bool overlap = false;
    while (std::fgets(line, sizeof(line), stream)) {
        unsigned long long start = 0, end = 0;
        if (std::sscanf(line, "%llx-%llx", &start, &end) != 2) continue;
        if (start < target.end && end > target.start) { overlap = true; break; }
    }
    std::fclose(stream);
    return overlap;
}

int ensureMapped(const Mapping& target, std::uintptr_t address, std::size_t size) {
    const auto containing = mapped.upper_bound(address);
    if (containing != mapped.begin()) {
        const Mapping& existing = std::prev(containing)->second;
        if (existing.start <= address && address < existing.end && size <= existing.end - address && existing.readable == target.readable && existing.writable == target.writable && existing.fileBacked == target.fileBacked) return 0;
    }
    auto next = mapped.lower_bound(target.start);
    if (next != mapped.end() && next->first == target.start && next->second.end == target.end && next->second.readable == target.readable && next->second.writable == target.writable && next->second.fileBacked == target.fileBacked) return 0;
    if (next != mapped.begin()) --next;
    while (next != mapped.end() && next->first < target.end) {
        if (next->second.end <= target.start) { ++next; continue; }
        const Mapping old = next->second;
        if (::munmap(reinterpret_cast<void*>(old.start), old.end - old.start) != 0) return -errno;
        next = mapped.erase(next);
    }
    if (overlapsOwnMapping(target)) return -EADDRINUSE;
    char command[64];
    const int length = std::snprintf(command, sizeof(command), "map_addr=0x%llx", static_cast<unsigned long long>(target.start));
    if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(command)) return -EINVAL;
    if (::write(mapFd, command, static_cast<std::size_t>(length)) != length) return -errno;
    Mapping actual{};
    if (!inspectSelfMapping(target.start, actual)) return -EFAULT;
    if (actual.end < target.end) {
        if (::munmap(reinterpret_cast<void*>(target.start), actual.end - target.start) != 0) return -errno;
        return -ESTALE;
    }
    mapped.emplace(target.start, target);
    return 0;
}

bool safeCopy(void* destination, const void* source, std::size_t size) {
    if (sigsetjmp(faultJump, 1) != 0) { copying = 0; return false; }
    copying = 1;
    std::memcpy(destination, source, size);
    copying = 0;
    return true;
}

int transfer(std::uint64_t address, void* data, std::size_t size, bool writing) {
    if (!size) return 0;
    if (address > UINTPTR_MAX || size > UINTPTR_MAX - address) return -ERANGE;
    auto* bytes = static_cast<std::uint8_t*>(data);
    std::uintptr_t current = static_cast<std::uintptr_t>(address);
    while (size) {
        Mapping target{};
        if (!findTargetMapping(current, target)) return -EFAULT;
        if (writing ? !target.writable || target.fileBacked : !target.readable) return -EACCES;
        const std::size_t chunk = std::min(size, static_cast<std::size_t>(target.end - current));
        const int status = ensureMapped(target, current, chunk);
        if (status) return status;
        if (writing) {
            if (!safeCopy(reinterpret_cast<void*>(current), bytes, chunk)) return -EFAULT;
        } else {
            if (!safeCopy(bytes, reinterpret_cast<const void*>(current), chunk)) return -EFAULT;
        }
        current += chunk;
        bytes += chunk;
        size -= chunk;
    }
    return 0;
}

bool reply(int fd, int status, std::uint32_t count = 0, std::uint64_t size = 0) {
    const Reply response{status, count, size};
    return writeFull(fd, &response, sizeof(response));
}

int run(int socket) {
    mapFd = ::open("/dev/map", O_WRONLY | O_CLOEXEC);
    if (mapFd < 0) { reply(socket, -errno); return 1; }
    char command[64];
    const int length = std::snprintf(command, sizeof(command), "bind=%ld", static_cast<long>(targetPid));
    if (::write(mapFd, command, static_cast<std::size_t>(length)) != length) { reply(socket, -errno); return 1; }
    if (!reply(socket, 0)) return 1;

    while (true) {
        Command request{};
        if (!readFull(socket, &request, sizeof(request))) return 0;
        if (request.operation == Operation::Quit) return 0;
        if (targetMaps.empty() || std::chrono::steady_clock::now() - lastTargetRefresh >= std::chrono::seconds(1)) refreshTargetMappings();
        if (request.size > MaxTransfer || request.count > MaxBatchEntries) { reply(socket, -E2BIG); continue; }
        if (request.operation == Operation::Read || request.operation == Operation::Write) {
            std::vector<std::uint8_t> data(static_cast<std::size_t>(request.size));
            if (request.operation == Operation::Write && !readFull(socket, data.data(), data.size())) return 1;
            const int status = transfer(request.address, data.data(), data.size(), request.operation == Operation::Write);
            if (!reply(socket, status, 1, status ? 0 : request.size)) return 1;
            if (!status && request.operation == Operation::Read && !writeFull(socket, data.data(), data.size())) return 1;
            continue;
        }
        if (request.operation == Operation::ReadBatch) {
            if (!request.count) { reply(socket, 0); continue; }
            std::vector<Span> spans(request.count);
            if (!readFull(socket, spans.data(), spans.size() * sizeof(Span))) return 1;
            std::uint64_t total = 0;
            for (const Span& span : spans) {
                if (span.size > MaxTransfer - total) { total = MaxTransfer + 1; break; }
                total += span.size;
            }
            if (total > MaxTransfer || total != request.size) { reply(socket, -E2BIG); continue; }
            std::vector<std::uint8_t> data(static_cast<std::size_t>(total));
            std::size_t offset = 0;
            int status = 0;
            for (const Span& span : spans) {
                status = transfer(span.address, span.size ? data.data() + offset : nullptr, static_cast<std::size_t>(span.size), false);
                if (status) break;
                offset += static_cast<std::size_t>(span.size);
            }
            if (!reply(socket, status, request.count, status ? 0 : total)) return 1;
            if (!status && !writeFull(socket, data.data(), data.size())) return 1;
            continue;
        }
        reply(socket, -EINVAL);
    }
}

}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    char* end = nullptr;
    const long parsed = std::strtol(argv[1], &end, 10);
    if (!end || *end || parsed <= 0 || parsed > INT32_MAX) return 2;
    targetPid = static_cast<pid_t>(parsed);
    struct sigaction action{};
    action.sa_handler = faultHandler;
    sigemptyset(&action.sa_mask);
    sigaction(SIGSEGV, &action, nullptr);
    sigaction(SIGBUS, &action, nullptr);
    return run(SocketFd);
}
