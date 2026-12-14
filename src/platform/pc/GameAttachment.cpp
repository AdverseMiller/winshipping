#include "platform/pc/GameAttachment.hpp"

#include "Config.hpp"
#include "platform/pc/Config.hpp"
#include "Offsets.hpp"
#include "Unreal.hpp"
#include "memory/GuestAddress.hpp"
#include "platform/pc/memory/WindowsAttach.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <utility>
#include <vector>

namespace Winshipping {
namespace {

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

template <typename T> std::optional<T> readValue(GuestProcess& process, std::uint64_t address) {
    T value{};
    if (process.read(address, MutableBytes(reinterpret_cast<std::uint8_t*>(&value), sizeof(value))) != 0) return std::nullopt;
    return value;
}

bool validPrimaryModule(GuestProcess& process, std::uint64_t imageBase) {
    WindowsModuleInfo module{};
    if (process.primary_module(&module) != 0 || module.base != imageBase || module.name.empty()) return false;
    std::array<std::uint8_t, 0x1000> header{};
    if (process.read(imageBase, MutableBytes(header)) != 0 || header[0] != 'M' || header[1] != 'Z') return false;
    std::uint32_t peOffset{};
    std::memcpy(&peOffset, header.data() + 0x3c, sizeof(peOffset));
    return peOffset <= 0x800 && peOffset + 4 <= header.size() && std::memcmp(header.data() + peOffset, "PE\0\0", 4) == 0;
}

bool validProcessDtb(WindowsKernel& os, std::uint32_t pid, std::uint64_t dtb, std::uint64_t imageBase) {
    WindowsProcessInfo candidateInfo{};
    if (os.process_info_by_pid(pid, &candidateInfo) != 0) return false;
    candidateInfo.dtb1 = dtb;
    candidateInfo.dtb2 = Address_INVALID;

    GuestProcess candidate;
    if (os.process_by_info(candidateInfo, &candidate) != 0) return false;
    return validPrimaryModule(candidate, imageBase);
}

bool validGameProcessDtb(WindowsKernel& os, std::uint32_t pid, std::uint64_t dtb, std::uint64_t imageBase) {
    const auto reject = [dtb](const char* stage) {
        if (std::getenv("WINSHIPPING_ATTACH_DEBUG")) std::cerr << "DTB 0x" << std::hex << dtb << std::dec << " rejected at " << stage << '\n';
        return false;
    };
    WindowsProcessInfo candidateInfo{};
    if (os.process_info_by_pid(pid, &candidateInfo) != 0) return reject("process info");
    candidateInfo.dtb1 = dtb;
    candidateInfo.dtb2 = Address_INVALID;
    GuestProcess candidate;
    if (os.process_by_info(candidateInfo, &candidate) != 0) return reject("process view");
    if (!validPrimaryModule(candidate, imageBase)) return reject("primary PE module");
    if (!Unreal::probeGameWorld(candidate, imageBase)) return reject("game world");

    const auto engine = readValue<std::uint64_t>(candidate, imageBase + Offsets::GEngine);
    if (!engine || !Memory::plausibleUserPointer(*engine)) return reject("engine");
    const auto viewport = readValue<std::uint64_t>(candidate, *engine + Offsets::GameViewport);
    if (!viewport || !Memory::plausibleUserPointer(*viewport)) return reject("viewport");
    const auto world = readValue<std::uint64_t>(candidate, *viewport + Offsets::ViewportWorld);
    if (!world || !Memory::plausibleUserPointer(*world)) return reject("world");
    const auto instance = readValue<std::uint64_t>(candidate, *world + Offsets::WorldOwningGameInstance);
    if (!instance || !Memory::plausibleUserPointer(*instance)) return reject("game instance");
    const auto players = readValue<RemoteArray>(candidate, *instance + Offsets::GameInstanceLocalPlayers);
    if (!players || players->count < 1 || players->count > 4 || players->capacity < players->count || !Memory::plausibleUserPointer(players->data)) return reject("local players");
    const auto localPlayer = readValue<std::uint64_t>(candidate, players->data);
    if (!localPlayer || !Memory::plausibleUserPointer(*localPlayer)) return reject("local player");
    const auto controller = readValue<std::uint64_t>(candidate, *localPlayer + Offsets::LocalPlayerPlayerController);
    if (!controller || !Memory::plausibleUserPointer(*controller)) return reject("controller");
    const auto vtable = readValue<std::uint64_t>(candidate, *controller);
    if (!vtable || !Memory::plausibleUserPointer(*vtable)) return reject("controller vtable");
    const auto firstFunction = readValue<std::uint64_t>(candidate, *vtable);
    if (!firstFunction || !Memory::plausibleUserAddress(*firstFunction)) return reject("controller vtable function");
    return true;
}

std::optional<std::uint64_t> discoverImageBase(WindowsKernel& os, const WindowsProcessInfo& processInfo, GuestPhysicalMemory& physicalMemory, std::uint64_t dtb, const Dtb::PhysicalRanges& ranges) {
    GuestProcess process;
    WindowsModuleInfo module{};
    if (os.process_by_info(processInfo, &process) == 0 && process.primary_module(&module) == 0 && module.base >= 0x10000 && module.base <= 0x00007FFFFFFFFFFF && (module.base & 0xFFFF) == 0) {
        std::cerr << "read image base 0x" << std::hex << module.base << " from native EPROCESS layout" << std::dec << '\n';
        return module.base;
    }
    std::array<std::uint8_t, 0x400> eprocess{};
    if (os.read(processInfo.address, MutableBytes(eprocess)) != 0) return std::nullopt;

    const auto plausibleImageBase = [](std::uint64_t address) {
        return address >= 0x10000 && address <= 0x00007FFFFFFFFFFF && (address & 0xFFFF) == 0;
    };

    std::uint64_t sectionBase = 0;
    std::memcpy(&sectionBase, eprocess.data() + Config::EprocessSectionBaseOffset, sizeof(sectionBase));
    if (plausibleImageBase(sectionBase)) {
        std::cerr << "read image base 0x" << std::hex << sectionBase << " from EPROCESS+0x" << Config::EprocessSectionBaseOffset << std::dec << '\n';
        return sectionBase;
    }

    std::vector<std::pair<std::size_t, std::uint64_t>> candidates;
    for (std::size_t offset = 0; offset + sizeof(std::uint64_t) <= eprocess.size(); offset += sizeof(std::uint64_t)) {
        std::uint64_t candidate = 0;
        std::memcpy(&candidate, eprocess.data() + offset, sizeof(candidate));
        if (!plausibleImageBase(candidate)) continue;
        if (std::find_if(candidates.begin(), candidates.end(), [candidate](const auto& entry) { return entry.second == candidate; }) == candidates.end()) candidates.emplace_back(offset, candidate);
    }

    for (const auto& [offset, candidate] : candidates) {
        if (!Dtb::mapsPeImage(physicalMemory, dtb, candidate, ranges)) continue;
        std::cerr << "discovered image base 0x" << std::hex << candidate << " in EPROCESS+0x" << offset << " using the reported DTB" << std::dec << '\n';
        return candidate;
    }

    if (candidates.size() == 1) {
        std::cerr << "discovered sole aligned image-base candidate 0x" << std::hex << candidates.front().second << " in EPROCESS+0x" << candidates.front().first << std::dec << '\n';
        return candidates.front().second;
    }

    for (const auto& [offset, candidate] : candidates) {
        const auto recoveredDtbs = Dtb::recoverPeCandidates(physicalMemory, candidate, ranges);
        for (const std::uint64_t recoveredDtb : recoveredDtbs) {
            if (!validProcessDtb(os, processInfo.pid, recoveredDtb, candidate)) continue;
            std::cerr << "validated image base 0x" << std::hex << candidate << " in EPROCESS+0x" << offset << " with DTB 0x" << recoveredDtb << std::dec << '\n';
            return candidate;
        }
    }
    return std::nullopt;
}

struct DtbCacheRecord {
    std::uint64_t processAddress;
    std::uint32_t pid;
    std::uint64_t imageBase;
    std::uint64_t reportedDtb;
    std::uint64_t recoveredDtb;
};

std::filesystem::path dtbCachePath() {
    std::error_code error;
    const std::filesystem::path directory = std::filesystem::temp_directory_path(error);
    return (error ? std::filesystem::path("/tmp") : directory) / "winshipping-dtb-v1.cache";
}

std::optional<DtbCacheRecord> loadDtbCache() {
    std::ifstream input(dtbCachePath());
    DtbCacheRecord record{};
    if (!(input >> std::hex >> record.processAddress >> record.pid >> record.imageBase >> record.reportedDtb >> record.recoveredDtb)) return std::nullopt;
    return record;
}

void saveDtbCache(const WindowsProcessInfo& processInfo, std::uint64_t imageBase, std::uint64_t recoveredDtb) {
    std::ofstream output(dtbCachePath(), std::ios::trunc);
    if (!output) return;
    output << std::hex << processInfo.address << ' ' << static_cast<std::uint32_t>(processInfo.pid) << ' ' << imageBase << ' ' << processInfo.dtb1 << ' ' << recoveredDtb << '\n';
}

std::optional<std::uint64_t> configureDtb(WindowsKernel& os, const WindowsProcessInfo& processInfo, GuestPhysicalMemory& physicalMemory, std::uint64_t imageBase, const Dtb::PhysicalRanges& ranges) {
    const std::uint32_t pid = processInfo.pid;
    const std::uint64_t reportedDtb = processInfo.dtb1;
    const std::uint64_t maskedDtb = Dtb::mask(reportedDtb);
    if (reportedDtb != maskedDtb) std::cerr << "masked protected DTB: 0x" << std::hex << reportedDtb << " -> 0x" << maskedDtb << std::dec << '\n';

    if (Dtb::mapsPeImage(physicalMemory, maskedDtb, imageBase, ranges) && validGameProcessDtb(os, pid, maskedDtb, imageBase)) return maskedDtb;

    const auto cached = loadDtbCache();
    if (cached.has_value() && cached->processAddress == processInfo.address && cached->pid == static_cast<std::uint32_t>(pid) && cached->imageBase == imageBase && cached->reportedDtb == reportedDtb) {
        if (Dtb::mapsPeImage(physicalMemory, cached->recoveredDtb, imageBase, ranges) && validGameProcessDtb(os, pid, cached->recoveredDtb, imageBase)) {
            std::cerr << "reused validated cached DTB 0x" << std::hex << cached->recoveredDtb << std::dec << '\n';
            return cached->recoveredDtb;
        }
    }

    std::cerr << "reported and cached DTBs did not map the live controller; scanning physical PML4 candidates\n";
    const auto candidates = Dtb::recoverPeCandidates(physicalMemory, imageBase, ranges);
    std::cerr << "found " << candidates.size() << " PE-valid DTB candidates\n";
    for (const std::uint64_t candidate : candidates) {
        if (!validGameProcessDtb(os, pid, candidate, imageBase)) continue;
        saveDtbCache(processInfo, imageBase, candidate);
        return candidate;
    }
    return std::nullopt;
}

}

std::optional<AttachedGame> findGame(WindowsKernel& os, GuestPhysicalMemory& physicalMemory, const Dtb::PhysicalRanges& ranges, std::string& reason) {
    std::vector<WindowsProcessInfo> candidates;
    os.process_info_list_callback([&](WindowsProcessInfo info) {
        if (windowsProcessNameMatches(info.name, Config::TargetProcessName)) candidates.push_back(std::move(info));
        return true;
    });
    if (candidates.empty()) {
        reason = "no Windows process name matches the configured game executable";
        return std::nullopt;
    }
    std::vector<AttachedGame> validated;
    std::vector<AttachedGame> worldValidated;
    std::vector<std::string> rejected;
    std::size_t unresolved = 0;
    for (const WindowsProcessInfo& candidate : candidates) {
        const auto base = discoverImageBase(os, candidate, physicalMemory, Dtb::mask(candidate.dtb1), ranges);
        if (!base.has_value()) {
            rejected.push_back("PID " + std::to_string(candidate.pid) + ": image base unavailable");
            ++unresolved;
            continue;
        }
        const auto dtb = configureDtb(os, candidate, physicalMemory, *base, ranges);
        if (!dtb.has_value()) {
            rejected.push_back("PID " + std::to_string(candidate.pid) + ": no validated DTB");
            ++unresolved;
            continue;
        }
        WindowsProcessInfo corrected{};
        if (os.process_info_by_pid(candidate.pid, &corrected) != 0 || corrected.address != candidate.address) {
            rejected.push_back("PID " + std::to_string(candidate.pid) + ": process changed during validation");
            ++unresolved;
            continue;
        }
        corrected.dtb1 = *dtb;
        corrected.dtb2 = Address_INVALID;
        GuestProcess process;
        std::string imageDiagnostic;
        if (os.process_by_info(corrected, &process) != 0) {
            rejected.push_back("PID " + std::to_string(candidate.pid) + ": process view unavailable");
            ++unresolved;
            continue;
        }
        const ProcessImageMatch nameMatch = inspectProcessImage(os, candidate, process, *base, Config::TargetProcessName, &imageDiagnostic);
        if (nameMatch == ProcessImageMatch::Other) {
            rejected.push_back("PID " + std::to_string(candidate.pid) + ": " + imageDiagnostic);
            continue;
        }
        if (nameMatch == ProcessImageMatch::Exact) {
            validated.push_back(AttachedGame{std::move(process), candidate.pid, candidate.address, *base, *dtb, false});
            continue;
        }
        if (!Unreal::probeGameWorld(process, *base)) {
            rejected.push_back("PID " + std::to_string(candidate.pid) + ": " + imageDiagnostic + "; game world unavailable");
            ++unresolved;
            continue;
        }
        worldValidated.push_back(AttachedGame{std::move(process), candidate.pid, candidate.address, *base, *dtb, true});
    }
    if (validated.size() == 1) {
        reason.clear();
        return std::move(validated.front());
    }
    if (validated.empty() && worldValidated.size() == 1 && unresolved == 0) {
        std::cerr << "using world-validated game process PID " << worldValidated.front().pid << " because its PEB image name is unavailable\n";
        reason.clear();
        return std::move(worldValidated.front());
    }
    reason = "name candidates=" + std::to_string(candidates.size()) + ", exact=" + std::to_string(validated.size()) + ", world-validated=" + std::to_string(worldValidated.size());
    for (const std::string& failure : rejected) reason += "; " + failure;
    return std::nullopt;
}

}
