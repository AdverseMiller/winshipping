#include "platform/linux/memory/LinuxDirectMemory.hpp"
#include "platform/linux/memory/DirectMemoryProtocol.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>

namespace Winshipping::Platform::Linux {
namespace {

namespace Protocol = DirectMemoryProtocol;

std::optional<std::uint64_t> processStartTime(pid_t pid) {
    std::ifstream input("/proc/" + std::to_string(pid) + "/stat");
    std::string line;
    if (!std::getline(input, line)) return std::nullopt;
    const auto nameEnd = line.rfind(')');
    if (nameEnd == std::string::npos || nameEnd + 2 >= line.size()) return std::nullopt;
    std::istringstream fields(line.substr(nameEnd + 2));
    std::string value;
    if (!(fields >> value) || value == "Z" || value == "X") return std::nullopt;
    for (unsigned field = 4; field <= 22; ++field) if (!(fields >> value)) return std::nullopt;
    try { return std::stoull(value); } catch (...) { return std::nullopt; }
}

}

LinuxDirectMemory::LinuxDirectMemory(pid_t pid, std::uint64_t startTime, int device) : pid_(pid), startTime_(startTime), device_(device) {}

LinuxDirectMemory::~LinuxDirectMemory() {
    detach();
}

std::unique_ptr<LinuxDirectMemory> LinuxDirectMemory::attach(pid_t pid, std::string& error) {
    error.clear();
    const auto startTime = processStartTime(pid);
    if (!startTime) { error = "target process is unavailable"; return nullptr; }
    const int device = open(Protocol::DevicePath, O_RDWR | O_CLOEXEC);
    if (device < 0) { error = std::string("open ") + Protocol::DevicePath + ": " + std::strerror(errno); return nullptr; }
    const std::int32_t target = pid;
    if (ioctl(device, Protocol::Bind, &target) != 0) { error = std::string("bind process: ") + std::strerror(errno); close(device); return nullptr; }
    if (processStartTime(pid) != startTime) { error = "target PID changed while attaching"; close(device); return nullptr; }
    return std::unique_ptr<LinuxDirectMemory>(new LinuxDirectMemory(pid, *startTime, device));
}

void LinuxDirectMemory::detach() {
    std::lock_guard lock(mutex_);
    if (device_ >= 0) close(device_);
    device_ = -1;
}

bool LinuxDirectMemory::attached() const {
    std::lock_guard lock(mutex_);
    return device_ >= 0 && processStartTime(pid_) == startTime_;
}

int LinuxDirectMemory::transfer(std::uint64_t address, void* data, std::size_t size, bool writing) {
    if (size == 0) return 0;
    if (size > Protocol::MaximumTransfer) return -1;
    const Protocol::Span span{address, 0, static_cast<std::uint32_t>(size)};
    const Protocol::Batch batch{reinterpret_cast<std::uint64_t>(&span), reinterpret_cast<std::uint64_t>(data), 1, static_cast<std::uint32_t>(size)};
    std::lock_guard lock(mutex_);
    if (device_ < 0) return -1;
    return ioctl(device_, writing ? Protocol::Write : Protocol::Read, &batch) == 0 ? 0 : -1;
}

int LinuxDirectMemory::read(std::uint64_t address, MutableBytes output) {
    return transfer(address, output.data(), output.size(), false);
}

int LinuxDirectMemory::write(std::uint64_t address, ConstBytes input) {
    return transfer(address, const_cast<std::uint8_t*>(input.data()), input.size(), true);
}

int LinuxDirectMemory::readBatch(MutableReadRequests reads) {
    if (reads.empty()) return 0;
    std::lock_guard lock(mutex_);
    if (device_ < 0) return -1;
    std::size_t index = 0;
    while (index < reads.size()) {
        std::vector<Protocol::Span> spans;
        std::size_t total = 0;
        while (index + spans.size() < reads.size() && spans.size() < Protocol::MaximumBatchEntries) {
            const ReadRequest& entry = reads.data()[index + spans.size()];
            if (entry.data.empty()) return -1;
            if (entry.data.size() > Protocol::MaximumTransfer - total) break;
            spans.push_back(Protocol::Span{entry.address, static_cast<std::uint32_t>(total), static_cast<std::uint32_t>(entry.data.size())});
            total += entry.data.size();
        }
        if (spans.empty()) return -1;
        std::vector<std::uint8_t> data(total);
        const Protocol::Batch batch{reinterpret_cast<std::uint64_t>(spans.data()), reinterpret_cast<std::uint64_t>(data.data()), static_cast<std::uint32_t>(spans.size()), static_cast<std::uint32_t>(total)};
        if (ioctl(device_, Protocol::Read, &batch) != 0) return -1;
        for (std::size_t item = 0; item < spans.size(); ++item) std::memcpy(reads.data()[index + item].data.data(), data.data() + spans[item].offset, spans[item].size);
        index += spans.size();
    }
    return 0;
}

}
