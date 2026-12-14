#include "platform/ps4/Ps4ProcessMemory.hpp"
#include "platform/ps4/ReadPlan.hpp"

#include <algorithm>
#include <limits>

namespace Winshipping::Ps4 {
namespace {

bool executableImage(const std::vector<MemoryMap>& maps, std::uint64_t& base, std::uint64_t& size) {
    base = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t end{};
    for (const MemoryMap& map : maps) {
        if (map.name != "executable" || !(map.protection & 1U)) continue;
        base = std::min(base, map.begin);
        end = std::max(end, map.end);
    }
    if (base == std::numeric_limits<std::uint64_t>::max() || end <= base) return false;
    size = end - base;
    return true;
}

}

Ps4ProcessMemory::Ps4ProcessMemory(std::unique_ptr<DebugTransport> transport, ProcessInfo process, std::vector<MemoryMap> maps, std::uint64_t imageBase, std::uint64_t imageSize, std::array<std::uint8_t, 32> codeFingerprint) : transport_(std::move(transport)), process_(std::move(process)), maps_(std::move(maps)), imageBase_(imageBase), imageSize_(imageSize), codeFingerprint_(codeFingerprint) {
    std::sort(maps_.begin(), maps_.end(), [](const MemoryMap& left, const MemoryMap& right) { return left.begin < right.begin; });
    nextIdentityCheck_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
}

std::unique_ptr<Ps4ProcessMemory> Ps4ProcessMemory::attachForeground(const std::string& host, std::uint16_t port, const std::string& expectedTitleId, std::string& error) {
    if (expectedTitleId.empty()) { error = "expected PS4 title ID is required"; return nullptr; }
    auto transport = std::make_unique<DebugTransport>();
    if (!transport->connectTo(host, port, error)) return nullptr;
    ProcessInfo process;
    if (!transport->foreground(process, error)) return nullptr;
    if (process.titleId != expectedTitleId) { error = "foreground PS4 title is " + process.titleId + ", expected " + expectedTitleId; return nullptr; }
    ProcessInfo confirmed;
    if (!transport->processInfo(process.pid, confirmed, error)) return nullptr;
    if (confirmed.titleId != expectedTitleId || confirmed.name != process.name) { error = "PS4 process identity changed during attach"; return nullptr; }
    std::vector<MemoryMap> maps;
    if (!transport->maps(process.pid, maps, error)) return nullptr;
    std::uint64_t imageBase{};
    std::uint64_t imageSize{};
    if (!executableImage(maps, imageBase, imageSize)) { error = "PS4 executable mapping was not found"; return nullptr; }
    if (imageSize < 0x1020) { error = "PS4 executable mapping is too small"; return nullptr; }
    std::array<std::uint8_t, 32> codeFingerprint{};
    if (!transport->read(process.pid, imageBase + 0x1000, codeFingerprint.data(), codeFingerprint.size(), error)) return nullptr;
    if (std::all_of(codeFingerprint.begin(), codeFingerprint.end(), [](std::uint8_t byte) { return byte == 0; })) { error = "PS4 executable code fingerprint is empty"; return nullptr; }
    return std::unique_ptr<Ps4ProcessMemory>(new Ps4ProcessMemory(std::move(transport), std::move(process), std::move(maps), imageBase, imageSize, codeFingerprint));
}

bool Ps4ProcessMemory::readable(std::uint64_t address, std::size_t size) const {
    if (!size || address > std::numeric_limits<std::uint64_t>::max() - size) return false;
    const auto map = std::upper_bound(maps_.begin(), maps_.end(), address, [](std::uint64_t point, const MemoryMap& range) { return point < range.begin; });
    if (map == maps_.begin()) return false;
    const MemoryMap& candidate = *std::prev(map);
    return (candidate.protection & 1U) && address >= candidate.begin && address + size <= candidate.end;
}

bool Ps4ProcessMemory::verifyIdentity(std::string& error) {
    if (invalid_) { error = lastError_; return false; }
    ProcessInfo foreground;
    if (!transport_->foreground(foreground, error)) { invalid_ = true; lastError_ = error; return false; }
    if (foreground.pid != process_.pid || foreground.titleId != process_.titleId || foreground.version != process_.version) { error = "PS4 foreground title changed"; invalid_ = true; lastError_ = error; return false; }
    ProcessInfo observed;
    if (!transport_->processInfo(process_.pid, observed, error)) { invalid_ = true; lastError_ = error; return false; }
    if (observed.titleId != process_.titleId || observed.name != process_.name) { error = "PS4 process identity changed"; invalid_ = true; lastError_ = error; return false; }
    std::vector<MemoryMap> maps;
    if (!transport_->maps(process_.pid, maps, error)) { invalid_ = true; lastError_ = error; return false; }
    std::uint64_t imageBase{};
    std::uint64_t imageSize{};
    if (!executableImage(maps, imageBase, imageSize) || imageBase != imageBase_ || imageSize != imageSize_) { error = "PS4 executable mapping changed"; invalid_ = true; lastError_ = error; return false; }
    std::array<std::uint8_t, 32> fingerprint{};
    if (!transport_->read(process_.pid, imageBase_ + 0x1000, fingerprint.data(), fingerprint.size(), error)) { invalid_ = true; lastError_ = error; return false; }
    if (fingerprint != codeFingerprint_) { error = "PS4 executable code fingerprint changed"; invalid_ = true; lastError_ = error; return false; }
    maps_ = std::move(maps);
    std::sort(maps_.begin(), maps_.end(), [](const MemoryMap& left, const MemoryMap& right) { return left.begin < right.begin; });
    nextIdentityCheck_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    return true;
}

int Ps4ProcessMemory::read(std::uint64_t address, MutableBytes output) {
    if (invalid_) return -1;
    if (output.empty()) return 0;
    if (std::chrono::steady_clock::now() >= nextIdentityCheck_ && !verifyIdentity(lastError_)) return -1;
    if (!readable(address, output.size())) { lastError_ = "PS4 read is outside a readable process mapping"; return -1; }
    std::size_t remaining = output.size();
    auto* cursor = output.data();
    while (remaining) {
        const std::size_t chunk = std::min<std::size_t>(remaining, 0x100000);
        if (!transport_->read(process_.pid, address, cursor, chunk, lastError_)) return -1;
        address += chunk;
        cursor += chunk;
        remaining -= chunk;
    }
    return 0;
}

int Ps4ProcessMemory::readBatch(MutableReadRequests reads) {
    if (invalid_) return -1;
    if (std::chrono::steady_clock::now() >= nextIdentityCheck_ && !verifyIdentity(lastError_)) return -1;
    std::vector<ReadSpan> spans;
    spans.reserve(reads.size());
    for (std::size_t index = 0; index < reads.size(); ++index) {
        const ReadRequest& request = reads.data()[index];
        if (request.data.empty()) continue;
        if (!request.data.data() || !readable(request.address, request.data.size())) { lastError_ = "PS4 batch read contains an unreadable range"; return -1; }
        spans.push_back(ReadSpan{request.address, request.data.size(), index});
    }
    const auto groups = planReadGroups(std::move(spans), [this](std::uint64_t address, std::size_t size) { return readable(address, size); });
    if (!groups) { lastError_ = "PS4 batch read range overflow"; return -1; }
    return executeReadGroups(*groups, reads, [this](std::uint64_t address, MutableBytes output) { return read(address, output) == 0; }) ? 0 : -1;
}

int Ps4ProcessMemory::write(std::uint64_t address, ConstBytes input) {
    (void)address;
    (void)input;
    lastError_ = "PS4 process writes are disabled";
    return -1;
}

}
