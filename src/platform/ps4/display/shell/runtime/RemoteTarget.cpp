#include "platform/ps4/display/shell/runtime/RemoteTarget.hpp"

#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cstring>
#include <string_view>

namespace Winshipping::Ps4::Shell {
namespace {

constexpr std::size_t MaximumProcesses = 256;
constexpr std::size_t InitialMaps = 32;

template <std::size_t N> bool equalsField(const char (&field)[N], std::string_view expected) {
    return expected.size() < N && std::memcmp(field, expected.data(), expected.size()) == 0 && field[expected.size()] == '\0';
}

bool matchingProcess(const RemoteProcessInfo& info, std::int32_t pid) {
    return info.pid == pid && equalsField(info.name, "eboot.bin") && equalsField(info.titleId, "CUSA07022");
}

std::optional<std::uint64_t> executableBase(const RemoteTargetOps& ops, std::int32_t pid) {
    std::array<RemoteMapEntry, InitialMaps> maps{};
    if (!ops.maps(ops.context, pid, maps.data(), maps.size())) return std::nullopt;
    std::uint64_t base{};
    for (const auto& map : maps) {
        if (!equalsField(map.name, "executable") || map.offset != 0 || (map.protection & 5u) != 5u || map.begin < 0x10000 || map.begin >= map.end || (map.begin & 0x3fffu)) continue;
        if (base && base != map.begin) return std::nullopt;
        base = map.begin;
    }
    return base ? std::optional<std::uint64_t>{base} : std::nullopt;
}

bool matchingBuild(const RemoteTargetOps& ops, std::int32_t pid, std::uint64_t imageBase) {
    std::array<std::uint8_t, 96> bytes{};
    if (!ops.read || ops.read(pid, imageBase + Offsets::BuildStringRva, bytes.data(), bytes.size()) != 0) return false;
    std::size_t length{};
    while (length + 1 < bytes.size()) {
        if (bytes[length] == 0 && bytes[length + 1] == 0) break;
        if (bytes[length + 1] != 0 || bytes[length] < 0x20 || bytes[length] > 0x7e) return false;
        length += 2;
    }
    if (length == 0 || length + 1 >= bytes.size()) return false;
    if (length / 2 != Offsets::BuildString.size()) return false;
    for (std::size_t index = 0; index < Offsets::BuildString.size(); ++index) if (bytes[index * 2] != static_cast<std::uint8_t>(Offsets::BuildString[index])) return false;
    return true;
}

bool verify(const RemoteTargetOps& ops, RemoteTarget target) {
    RemoteProcessInfo info{};
    if (!ops.info(ops.context, target.pid, info) || !matchingProcess(info, target.pid)) return false;
    const auto base = executableBase(ops, target.pid);
    return base && *base == target.imageBase && matchingBuild(ops, target.pid, target.imageBase);
}

}

std::optional<RemoteTarget> discoverRemoteTarget(const RemoteTargetOps& ops, std::string& error, RemoteDiscoveryStage* stage) {
    if (stage) *stage = RemoteDiscoveryStage::Unavailable;
    if (!ops.list || !ops.info || !ops.maps || !ops.read) { error = "PS4 remote target callbacks are incomplete"; return std::nullopt; }
    std::array<RemoteProcessEntry, MaximumProcesses> processes{};
    std::size_t count{};
    if (!ops.list(ops.context, processes.data(), processes.size(), count) || count > processes.size()) { error = "PS4 process inventory is unavailable or too large"; return std::nullopt; }
    if (stage) *stage = RemoteDiscoveryStage::Listed;
    std::optional<RemoteTarget> match;
    for (std::size_t index = 0; index < count; ++index) {
        const auto& process = processes[index];
        if (!equalsField(process.name, "eboot.bin") || process.pid <= 0) continue;
        if (stage) *stage = RemoteDiscoveryStage::Candidate;
        RemoteProcessInfo info{};
        if (!ops.info(ops.context, process.pid, info) || !matchingProcess(info, process.pid)) continue;
        if (stage) *stage = RemoteDiscoveryStage::Identity;
        const auto base = executableBase(ops, process.pid);
        if (!base) continue;
        if (stage) *stage = RemoteDiscoveryStage::Image;
        if (!matchingBuild(ops, process.pid, *base)) continue;
        if (stage) *stage = RemoteDiscoveryStage::Build;
        if (match) {
            if (stage) *stage = RemoteDiscoveryStage::Duplicate;
            error = "multiple matching target processes";
            return std::nullopt;
        }
        match = RemoteTarget{process.pid, *base};
    }
    if (!match) { error = "PS4 target build 43.11 is not available"; return std::nullopt; }
    if (!verify(ops, *match)) {
        if (stage) *stage = RemoteDiscoveryStage::Recheck;
        error = "target process changed during discovery";
        return std::nullopt;
    }
    if (stage) *stage = RemoteDiscoveryStage::Ready;
    return match;
}

bool remoteTargetStillCurrent(const RemoteTargetOps& ops, RemoteTarget target, std::string& error) {
    if (target.pid <= 0 || target.imageBase < 0x10000 || !ops.info || !ops.maps || !ops.read || !verify(ops, target)) { error = "target process, image, or build changed"; return false; }
    return true;
}

}
