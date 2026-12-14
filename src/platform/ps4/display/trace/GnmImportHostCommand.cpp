#include "platform/ps4/display/trace/GnmImportHostCommand.hpp"

#include "platform/ps4/Offsets.hpp"

#include <array>
#include <cstring>
#include <limits>
#include <sstream>

namespace Winshipping::Ps4::Display::Trace {
namespace {

constexpr std::uint64_t ThunkRva = 0x0D38D620;
constexpr std::uint64_t SlotRva = 0x10CB2908;
constexpr std::uint64_t ExpectedTargetMapOffset = 0x1690;
constexpr std::uint64_t MaxUserAddress = 0x0000800000000000ULL;
constexpr const char* GnmLibrary = "libSceGnmDriverForNeoMode.sprx";
constexpr std::uint16_t Read = 1;
constexpr std::uint16_t Execute = 4;

struct Candidate {
    std::uint64_t thunk{};
    std::uint64_t slot{};
    std::uint64_t target{};
    MemoryMap thunkMap;
    MemoryMap slotMap;
    MemoryMap targetMap;
};

bool add(std::uint64_t left, std::uint64_t right, std::uint64_t& result) {
    if (left > std::numeric_limits<std::uint64_t>::max() - right) return false;
    result = left + right;
    return true;
}

bool contains(const MemoryMap& map, std::uint64_t address, std::size_t length) { return map.begin <= address && address < map.end && length <= map.end - address; }

bool mapAt(const std::vector<MemoryMap>& maps, std::uint64_t address, std::size_t length, MemoryMap& result) {
    std::size_t matches{};
    for (const auto& map : maps) {
        if (!contains(map, address, length)) continue;
        result = map;
        ++matches;
    }
    return matches == 1;
}

bool sameMap(const MemoryMap& left, const MemoryMap& right) { return left.begin == right.begin && left.end == right.end && left.offset == right.offset && left.protection == right.protection && left.name == right.name; }

bool sameCandidate(const Candidate& left, const Candidate& right) { return left.thunk == right.thunk && left.slot == right.slot && left.target == right.target && sameMap(left.thunkMap, right.thunkMap) && sameMap(left.slotMap, right.slotMap) && sameMap(left.targetMap, right.targetMap); }

bool imageMatches(const std::vector<MemoryMap>& maps, std::uint64_t expectedBase, std::uint64_t expectedSize) {
    std::uint64_t base = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t codeBase = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t end{};
    for (const auto& map : maps) {
        if (map.name != "executable" || !(map.protection & Read) || map.begin >= map.end) continue;
        if (map.begin < base) base = map.begin;
        if ((map.protection & Execute) && map.begin < codeBase) codeBase = map.begin;
        if (map.end > end) end = map.end;
    }
    return base == expectedBase && codeBase == expectedBase && end > base && end - base == expectedSize;
}

bool buildMatches(const std::vector<MemoryMap>& maps, std::uint64_t base, std::uint64_t size, GnmImportProbeAccess access) {
    const auto expected = Offsets::BuildString;
    if (expected.empty() || expected.size() > 63 || Offsets::BuildStringRva > size || (expected.size() + 1u) * 2u > size - Offsets::BuildStringRva) return false;
    std::uint64_t address{};
    if (!add(base, Offsets::BuildStringRva, address)) return false;
    MemoryMap map;
    if (!mapAt(maps, address, (expected.size() + 1u) * 2u, map) || map.name != "executable" || !(map.protection & Read)) return false;
    std::array<std::uint8_t, 128> bytes{};
    if (!access.read(access.context, address, bytes.data(), (expected.size() + 1u) * 2u)) return false;
    for (std::size_t index = 0; index < expected.size(); ++index) {
        if (bytes[index * 2u] != static_cast<std::uint8_t>(expected[index]) || bytes[index * 2u + 1u] != 0) return false;
    }
    return bytes[expected.size() * 2u] == 0 && bytes[expected.size() * 2u + 1u] == 0;
}

bool sample(std::uint64_t base, std::uint64_t size, GnmImportProbeAccess access, Candidate& candidate, std::string& error) {
    std::vector<MemoryMap> maps;
    if (!access.maps(access.context, maps) || maps.empty() || maps.size() > 65536u || !imageMatches(maps, base, size)) { error = "PS4 executable mapping changed or is ambiguous"; return false; }
    if (ThunkRva > size || 16u > size - ThunkRva || SlotRva > size || 8u > size - SlotRva || !add(base, ThunkRva, candidate.thunk) || !add(base, SlotRva, candidate.slot) || candidate.thunk < 0x10000 || candidate.slot >= MaxUserAddress || (candidate.slot & 7u)) { error = "PS4 GNM import address is outside the current image"; return false; }
    if (!buildMatches(maps, base, size, access)) { error = "PS4 GNM import probe rejected the internal build marker"; return false; }
    if (!mapAt(maps, candidate.thunk, 16u, candidate.thunkMap) || candidate.thunkMap.name != "executable" || candidate.thunkMap.protection != (Read | Execute) || !mapAt(maps, candidate.slot, 8u, candidate.slotMap) || candidate.slotMap.name != "executable" || candidate.slotMap.protection != Read) { error = "PS4 GNM import thunk or read-only slot mapping differs from the saved build"; return false; }
    std::array<std::uint8_t, 16> thunk{};
    if (!access.read(access.context, candidate.thunk, thunk.data(), thunk.size()) || thunk[0] != 0xFF || thunk[1] != 0x25) { error = "PS4 GNM import thunk is unreadable or has changed"; return false; }
    for (std::size_t index = 6; index < thunk.size(); ++index) {
        if (thunk[index] != 0xCC) { error = "PS4 GNM import thunk padding has changed"; return false; }
    }
    std::int32_t displacement{};
    std::memcpy(&displacement, thunk.data() + 2, sizeof(displacement));
    const auto resolved = static_cast<std::int64_t>(candidate.thunk) + 6 + static_cast<std::int64_t>(displacement);
    if (resolved < 0 || static_cast<std::uint64_t>(resolved) != candidate.slot) { error = "PS4 GNM import thunk RIP displacement does not resolve to the saved slot"; return false; }
    if (!access.read(access.context, candidate.slot, &candidate.target, sizeof(candidate.target)) || candidate.target < 0x10000 || candidate.target >= MaxUserAddress || !mapAt(maps, candidate.target, 1u, candidate.targetMap) || candidate.targetMap.name != GnmLibrary || candidate.targetMap.protection != (Read | Execute) || candidate.targetMap.offset != 0 || candidate.target - candidate.targetMap.begin != ExpectedTargetMapOffset) { error = "PS4 GNM import target differs from the expected library entry"; return false; }
    return true;
}

bool checkedIdentity(GnmImportProbeAccess access, std::string& error) {
    if (access.verifyIdentity(access.context, error)) return true;
    if (error.empty()) error = "PS4 foreground process identity changed";
    return false;
}

}

bool printGnmSubmitImportCandidate(const ProcessInfo& process, std::uint64_t imageBase, std::uint64_t imageSize, GnmImportProbeAccess access, std::ostream& output, std::string& error) {
    error.clear();
    if (!process.pid || process.name != "eboot.bin" || process.titleId != "CUSA07022" || process.version != "05.28" || imageBase < 0x10000 || (imageBase & 0xFFFu) || imageBase >= MaxUserAddress || imageSize < SlotRva + 8u || imageSize > MaxUserAddress - imageBase || !access.context || !access.read || !access.verifyIdentity || !access.maps) { error = "PS4 GNM import probe requires eboot.bin CUSA07022 package 05.28 and a verified read-only target"; return false; }
    if (!checkedIdentity(access, error)) return false;
    Candidate first;
    if (!sample(imageBase, imageSize, access, first, error)) return false;
    if (!checkedIdentity(access, error)) return false;
    Candidate second;
    if (!sample(imageBase, imageSize, access, second, error)) return false;
    if (!checkedIdentity(access, error)) return false;
    std::vector<MemoryMap> maps;
    MemoryMap finalThunk;
    MemoryMap finalSlot;
    MemoryMap finalTarget;
    if (!access.maps(access.context, maps) || maps.empty() || maps.size() > 65536u || !imageMatches(maps, imageBase, imageSize) || !mapAt(maps, second.thunk, 16u, finalThunk) || !mapAt(maps, second.slot, 8u, finalSlot) || !mapAt(maps, second.target, 1u, finalTarget) || !sameMap(second.thunkMap, finalThunk) || !sameMap(second.slotMap, finalSlot) || !sameMap(second.targetMap, finalTarget) || !sameCandidate(first, second)) { error = "PS4 GNM import candidate or mappings changed between verified samples"; return false; }
    std::ostringstream text;
    text << "PS4 GNM submit import candidate: title=" << process.titleId << " package=" << process.version << " pid=" << process.pid << " image=0x" << std::hex << imageBase << " thunk=0x" << second.thunk << " slot=0x" << second.slot << " target=0x" << second.target << " target_module=" << GnmLibrary << " target_map_offset=0x" << ExpectedTargetMapOffset << " slot_protection=0x" << second.slotMap.protection << " read_only=1 call_frequency_unverified=1 hook_unverified=1\n";
    output << text.str();
    return true;
}

}
