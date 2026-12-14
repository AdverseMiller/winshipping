#include "platform/linux/memory/LinuxProcessMemory.hpp"
#include "platform/linux/memory/MapProtocol.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <limits>
#include <spawn.h>
#include <sstream>
#include <string_view>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

namespace Winshipping::Platform::Linux {

namespace {

using namespace MapProtocol;

std::string lowercase(std::string value) {
    for (char& letter : value) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return value;
}

std::string basename(std::string value) {
    const auto slash = value.find_last_of("/\\");
    if (slash != std::string::npos) value.erase(0, slash + 1);
    return lowercase(value);
}

struct ImageMapping {
    std::uint64_t start{};
    std::uint64_t end{};
    std::uint64_t offset{};
    std::string device;
    std::string inode;
    std::string path;
    bool readable{};
    bool executable{};
};

bool parseImageMapping(const std::string& line, ImageMapping& mapping) {
    std::istringstream fields(line);
    std::string range, permissions, offsetText;
    if (!(fields >> range >> permissions >> offsetText >> mapping.device >> mapping.inode)) return false;
    const auto dash = range.find('-');
    if (dash == std::string::npos || permissions.size() < 3) return false;
    try {
        mapping.start = std::stoull(range.substr(0, dash), nullptr, 16);
        mapping.end = std::stoull(range.substr(dash + 1), nullptr, 16);
        mapping.offset = std::stoull(offsetText, nullptr, 16);
    } catch (...) { return false; }
    if (mapping.start >= mapping.end) return false;
    mapping.readable = permissions[0] == 'r';
    mapping.executable = permissions[2] == 'x';
    std::getline(fields, mapping.path);
    const auto first = mapping.path.find_first_not_of(' ');
    if (first == std::string::npos) mapping.path.clear();
    else mapping.path.erase(0, first);
    constexpr std::string_view deletedSuffix{" (deleted)"};
    if (mapping.path.size() > deletedSuffix.size() && mapping.path.compare(mapping.path.size() - deletedSuffix.size(), deletedSuffix.size(), deletedSuffix) == 0) mapping.path.erase(mapping.path.size() - deletedSuffix.size());
    return true;
}

std::optional<std::uint64_t> preferredPeImageBase(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return std::nullopt;
    std::array<std::uint8_t, 4096> header{};
    input.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size()));
    const std::size_t length = static_cast<std::size_t>(input.gcount());
    if (length < 0x100 || header[0] != 'M' || header[1] != 'Z') return std::nullopt;
    std::uint32_t peOffset{};
    std::memcpy(&peOffset, header.data() + 0x3C, sizeof(peOffset));
    if (peOffset > length - 0x40 || std::memcmp(header.data() + peOffset, "PE\0\0", 4) != 0) return std::nullopt;
    const std::size_t optionalOffset = static_cast<std::size_t>(peOffset) + 24;
    std::uint16_t magic{};
    std::memcpy(&magic, header.data() + optionalOffset, sizeof(magic));
    if (magic == 0x20B) {
        std::uint64_t imageBase{};
        std::memcpy(&imageBase, header.data() + optionalOffset + 24, sizeof(imageBase));
        return imageBase;
    }
    if (magic == 0x10B) {
        std::uint32_t imageBase{};
        std::memcpy(&imageBase, header.data() + optionalOffset + 28, sizeof(imageBase));
        return imageBase;
    }
    return std::nullopt;
}

bool pidEntry(const char* name) {
    if (!*name) return false;
    for (const char* cursor = name; *cursor; ++cursor) if (!std::isdigit(static_cast<unsigned char>(*cursor))) return false;
    return true;
}

bool matchingCommand(pid_t pid, const std::string& wanted) {
    std::ifstream input("/proc/" + std::to_string(pid) + "/cmdline", std::ios::binary);
    if (!input) return false;
    std::string arg;
    while (std::getline(input, arg, '\0')) {
        if (basename(arg) == wanted) return true;
    }
    return false;
}

std::optional<std::uint64_t> processStartTime(pid_t pid) {
    std::ifstream input("/proc/" + std::to_string(pid) + "/stat");
    std::string line;
    if (!std::getline(input, line)) return std::nullopt;
    const auto nameEnd = line.rfind(')');
    if (nameEnd == std::string::npos || nameEnd + 2 >= line.size()) return std::nullopt;
    std::istringstream fields(line.substr(nameEnd + 2));
    std::string value;
    if (!(fields >> value) || value == "Z" || value == "X") return std::nullopt;
    for (unsigned field = 4; field <= 22; ++field) {
        if (!(fields >> value)) return std::nullopt;
    }
    try { return std::stoull(value); } catch (...) { return std::nullopt; }
}

bool exchange(int socket, const Command& request, const void* payload, std::size_t payloadSize, Reply& response) {
    return writeFull(socket, &request, sizeof(request)) && (!payloadSize || writeFull(socket, payload, payloadSize)) && readFull(socket, &response, sizeof(response));
}

bool reapUntil(pid_t pid, std::chrono::steady_clock::time_point deadline) {
    while (std::chrono::steady_clock::now() < deadline) {
        if (waitpid(pid, nullptr, WNOHANG) != 0) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return waitpid(pid, nullptr, WNOHANG) != 0;
}

void stopHelper(pid_t pid) {
    if (pid <= 0) return;
    if (reapUntil(pid, std::chrono::steady_clock::now() + std::chrono::milliseconds(100))) return;
    kill(pid, SIGTERM);
    if (reapUntil(pid, std::chrono::steady_clock::now() + std::chrono::milliseconds(100))) return;
    kill(pid, SIGKILL);
    if (reapUntil(pid, std::chrono::steady_clock::now() + std::chrono::milliseconds(100))) return;
    std::thread([pid] { waitpid(pid, nullptr, 0); }).detach();
}

}

std::vector<pid_t> findTargetPids(const std::string& imageName) {
    std::vector<pid_t> results;
    DIR* directory = opendir("/proc");
    if (!directory) return results;
    const std::string wanted = basename(imageName);
    while (const dirent* entry = readdir(directory)) {
        if (!pidEntry(entry->d_name)) continue;
        const long parsed = std::strtol(entry->d_name, nullptr, 10);
        if (parsed <= 0 || parsed > std::numeric_limits<pid_t>::max()) continue;
        const pid_t pid = static_cast<pid_t>(parsed);
        if (matchingCommand(pid, wanted)) results.push_back(pid);
    }
    closedir(directory);
    std::sort(results.begin(), results.end());
    return results;
}

std::vector<std::uint64_t> findPeImageCandidates(pid_t pid, const std::string& imageName, std::string* error) {
    if (error) error->clear();
    const std::string mapsPath = "/proc/" + std::to_string(pid) + "/maps";
    std::ifstream input(mapsPath);
    if (!input) {
        const int savedErrno = errno;
        if (error) *error = "cannot read " + mapsPath + ": " + std::strerror(savedErrno);
        return {};
    }
    const std::string wanted = basename(imageName);
    std::vector<ImageMapping> mappings;
    std::string executablePath;
    std::string line;
    while (std::getline(input, line)) {
        ImageMapping mapping{};
        if (!parseImageMapping(line, mapping)) continue;
        if (mapping.offset == 0 && basename(mapping.path) == wanted) executablePath = mapping.path;
        mappings.push_back(std::move(mapping));
    }
    if (input.bad()) {
        if (error) *error = "could not finish reading " + mapsPath;
        return {};
    }
    const auto preferred = executablePath.empty() ? std::nullopt : preferredPeImageBase(executablePath);
    std::vector<std::uint64_t> candidates;
    for (std::size_t index = 0; index + 1 < mappings.size(); ++index) {
        const ImageMapping& first = mappings[index];
        const ImageMapping& second = mappings[index + 1];
        if (!first.readable || first.offset != 0 || first.path.empty() || !second.executable) continue;
        if (first.end != second.start || first.device != second.device || first.inode != second.inode || first.path != second.path || second.offset != first.end - first.start) continue;
        if (first.path.compare(0, 19, "/memfd:wine-mapping") != 0 && basename(first.path) != wanted) continue;
        candidates.push_back(first.start);
    }
    if (preferred) {
        const auto distance = [preferred](std::uint64_t address) { return address >= *preferred ? address - *preferred : *preferred - address; };
        std::stable_sort(candidates.begin(), candidates.end(), [&](std::uint64_t left, std::uint64_t right) { return distance(left) < distance(right); });
    }
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    if (candidates.empty() && error) *error = "loaded PE image mapping not found in " + mapsPath;
    return candidates;
}

std::optional<std::uint64_t> findPeImageBase(pid_t pid, const std::string& imageName) {
    const auto candidates = findPeImageCandidates(pid, imageName);
    if (candidates.empty()) return std::nullopt;
    return candidates.front();
}

LinuxProcessMemory::LinuxProcessMemory(pid_t targetPid, std::uint64_t targetStartTime, pid_t helperPid, int socket) : targetPid_(targetPid), targetStartTime_(targetStartTime), helperPid_(helperPid), socket_(socket) {}

LinuxProcessMemory::~LinuxProcessMemory() {
    detach();
}

std::unique_ptr<LinuxProcessMemory> LinuxProcessMemory::attach(pid_t pid, const std::string& helperPath, std::string& error) {
    error.clear();
    if (pid <= 0 || helperPath.empty()) { error = "invalid target PID or mapper helper path"; return nullptr; }
    const auto identity = processStartTime(pid);
    if (!identity) { error = "target process is unavailable"; return nullptr; }
    int sockets[2]{};
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) != 0) { error = std::string("socketpair: ") + std::strerror(errno); return nullptr; }
    posix_spawn_file_actions_t actions;
    int actionStatus = posix_spawn_file_actions_init(&actions);
    if (actionStatus) { close(sockets[0]); close(sockets[1]); error = std::string("mapper helper setup: ") + std::strerror(actionStatus); return nullptr; }
    if (sockets[1] == SocketFd) fcntl(sockets[1], F_SETFD, 0);
    if (!actionStatus) actionStatus = posix_spawn_file_actions_addclose(&actions, sockets[0]);
    if (!actionStatus) actionStatus = posix_spawn_file_actions_adddup2(&actions, sockets[1], SocketFd);
    if (!actionStatus && sockets[1] != SocketFd) actionStatus = posix_spawn_file_actions_addclose(&actions, sockets[1]);
    if (actionStatus) {
        posix_spawn_file_actions_destroy(&actions);
        close(sockets[0]);
        close(sockets[1]);
        error = std::string("mapper helper setup: ") + std::strerror(actionStatus);
        return nullptr;
    }
    const std::string pidText = std::to_string(pid);
    char* argv[] = {const_cast<char*>(helperPath.c_str()), const_cast<char*>(pidText.c_str()), nullptr};
    pid_t helperPid = 0;
    const int spawnStatus = posix_spawn(&helperPid, helperPath.c_str(), &actions, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(sockets[1]);
    if (spawnStatus) { close(sockets[0]); error = std::string("start mapper helper: ") + std::strerror(spawnStatus); return nullptr; }
    Reply response{};
    if (!readFull(sockets[0], &response, sizeof(response)) || response.status) {
        error = response.status ? std::string("/dev/map bind failed: ") + std::strerror(-response.status) : "mapper helper did not answer";
        close(sockets[0]);
        stopHelper(helperPid);
        return nullptr;
    }
    if (processStartTime(pid) != identity) { error = "target PID changed while attaching"; close(sockets[0]); stopHelper(helperPid); return nullptr; }
    return std::unique_ptr<LinuxProcessMemory>(new LinuxProcessMemory(pid, *identity, helperPid, sockets[0]));
}

bool LinuxProcessMemory::attached() const {
    std::lock_guard lock(mutex_);
    return socket_ >= 0 && processStartTime(targetPid_) == targetStartTime_;
}

void LinuxProcessMemory::detachUnlocked() {
    if (socket_ < 0) return;
    shutdown(socket_, SHUT_RDWR);
    close(socket_);
    socket_ = -1;
    stopHelper(helperPid_);
    helperPid_ = 0;
}

void LinuxProcessMemory::detach() {
    std::lock_guard lock(mutex_);
    detachUnlocked();
}

int LinuxProcessMemory::read(std::uint64_t address, MutableBytes output) {
    if (output.size() > MaxTransfer) return -1;
    std::lock_guard lock(mutex_);
    if (socket_ < 0) return -1;
    const Command request{Operation::Read, 1, address, output.size()};
    Reply response{};
    if (!exchange(socket_, request, nullptr, 0, response)) { detachUnlocked(); return -1; }
    if (response.status) return -1;
    if (response.size != output.size() || !readFull(socket_, output.data(), output.size())) {
        detachUnlocked();
        return -1;
    }
    return 0;
}

int LinuxProcessMemory::write(std::uint64_t address, ConstBytes input) {
    if (input.size() > MaxTransfer) return -1;
    std::lock_guard lock(mutex_);
    if (socket_ < 0) return -1;
    const Command request{Operation::Write, 1, address, input.size()};
    Reply response{};
    if (!exchange(socket_, request, input.data(), input.size(), response)) { detachUnlocked(); return -1; }
    return response.status ? -1 : 0;
}

int LinuxProcessMemory::readBatch(MutableReadRequests reads) {
    std::lock_guard lock(mutex_);
    if (socket_ < 0) return -1;
    std::size_t index = 0;
    while (index < reads.size()) {
        std::vector<Span> spans;
        std::size_t total = 0;
        while (index + spans.size() < reads.size() && spans.size() < MaxBatchEntries) {
            const ReadRequest& entry = reads.data()[index + spans.size()];
            if (entry.data.size() > MaxTransfer) return -1;
            if (entry.data.size() > MaxTransfer - total) break;
            spans.push_back({entry.address, entry.data.size()});
            total += entry.data.size();
        }
        if (spans.empty()) return -1;
        const Command request{Operation::ReadBatch, static_cast<std::uint32_t>(spans.size()), 0, total};
        Reply response{};
        if (!exchange(socket_, request, spans.data(), spans.size() * sizeof(Span), response)) { detachUnlocked(); return -1; }
        if (response.status) return -1;
        if (response.count != spans.size() || response.size != total) {
            detachUnlocked();
            return -1;
        }
        std::vector<std::uint8_t> data(total);
        if (!readFull(socket_, data.data(), data.size())) { detachUnlocked(); return -1; }
        std::size_t offset = 0;
        for (std::size_t item = 0; item < spans.size(); ++item) {
            if (spans[item].size) std::memcpy(reads.data()[index + item].data.data(), data.data() + offset, static_cast<std::size_t>(spans[item].size));
            offset += static_cast<std::size_t>(spans[item].size);
        }
        index += spans.size();
    }
    return 0;
}

}
