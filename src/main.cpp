#include "Config.hpp"
#include "BoxOverlay.hpp"
#include "app/MenuSettings.hpp"
#include "memory/Dtb.hpp"
#include "memory/NativeMemory.hpp"
#include "memory/WindowsAttach.hpp"
#include "diagnostics/OffsetProbe.hpp"
#include "input/EvdevMouse.hpp"
#include "input/MouseMotion.hpp"
#include "overlay/native/Tu104PersistentPlane.hpp"
#include "ui/ControlMenu.hpp"
#include "Unreal.hpp"


#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

volatile std::sig_atomic_t stopRequested = 0;

void requestStop(int) {
    stopRequested = 1;
}

struct Arguments : MenuSettings {
    std::optional<unsigned> displayHead;
    std::optional<std::string> mouseEvdev;
    bool noPause{};
    bool clearAim{};
    bool readOnly{};
    bool offsetProbe{};
    bool boneProbe{};
};

std::optional<Unreal::WeaponCategory> parseWeaponCategory(std::string_view value) {
    std::string normalized;
    normalized.reserve(value.size());
    for (const unsigned char character : value) normalized.push_back(static_cast<char>(std::tolower(character)));
    if (normalized == "unknown" || normalized == "other") return Unreal::WeaponCategory::Unknown;
    if (normalized == "pistol") return Unreal::WeaponCategory::Pistol;
    if (normalized == "shotgun") return Unreal::WeaponCategory::Shotgun;
    if (normalized == "rifle") return Unreal::WeaponCategory::Rifle;
    if (normalized == "smg") return Unreal::WeaponCategory::Smg;
    if (normalized == "sniper") return Unreal::WeaponCategory::Sniper;
    if (normalized == "launcher") return Unreal::WeaponCategory::Launcher;
    if (normalized == "bow") return Unreal::WeaponCategory::Bow;
    if (normalized == "minigun") return Unreal::WeaponCategory::Minigun;
    if (normalized == "melee") return Unreal::WeaponCategory::Melee;
    if (normalized == "utility") return Unreal::WeaponCategory::Utility;
    if (normalized == "unarmed") return Unreal::WeaponCategory::Unarmed;
    return std::nullopt;
}

std::optional<double> parseSmoothingValue(std::string_view value) {
    std::size_t consumed = 0;
    double parsed{};
    try {
        parsed = std::stod(std::string(value), &consumed);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (consumed != value.size() || !std::isfinite(parsed) || parsed < 1.0) return std::nullopt;
    return parsed;
}

std::optional<double> parseMouseDegreesPerCount(std::string_view value) {
    std::size_t consumed{};
    double parsed{};
    try {
        parsed = std::stod(std::string(value), &consumed);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (consumed != value.size() || !std::isfinite(parsed) || parsed < 0.001 || parsed > 0.2) return std::nullopt;
    return parsed;
}

bool hasWeaponSmoothing(const Arguments& arguments) {
    return std::any_of(arguments.weaponSmoothing.begin(), arguments.weaponSmoothing.end(), [](const std::optional<double>& smoothing) { return smoothing.has_value(); });
}

std::optional<double> configuredWeaponSmoothing(const Arguments& arguments, const std::optional<Unreal::WeaponSnapshot>& weapon) {
    if (!weapon.has_value()) return std::nullopt;
    const std::size_t index = static_cast<std::size_t>(weapon->category);
    if (index >= arguments.weaponSmoothing.size()) return std::nullopt;
    return arguments.weaponSmoothing[index];
}

double effectivePawnSmoothing(const Arguments& arguments, const std::optional<std::uint64_t>& vehicle, const std::optional<Unreal::WeaponSnapshot>& weapon) {
    double smoothing = arguments.smoothing;
    if (arguments.vehicleSmoothing.has_value() && vehicle.has_value() && *vehicle != 0) smoothing = *arguments.vehicleSmoothing;
    const auto weaponSmoothing = configuredWeaponSmoothing(arguments, weapon);
    if (weaponSmoothing.has_value()) smoothing = *weaponSmoothing;
    return smoothing;
}

std::string_view itemRarityName(Unreal::ItemRarity rarity) {
    switch (rarity) {
        case Unreal::ItemRarity::Common: return "Common";
        case Unreal::ItemRarity::Uncommon: return "Uncommon";
        case Unreal::ItemRarity::Rare: return "Rare";
        case Unreal::ItemRarity::Epic: return "Epic";
        case Unreal::ItemRarity::Legendary: return "Legendary";
        case Unreal::ItemRarity::Mythic: return "Mythic";
        case Unreal::ItemRarity::Transcendent: return "Transcendent";
        case Unreal::ItemRarity::Unattainable: return "Unattainable";
    }
    return "Unknown";
}

std::optional<Unreal::ItemRarity> parseItemRarity(std::string_view value) {
    std::string normalized;
    normalized.reserve(value.size());
    for (const unsigned char character : value) normalized.push_back(static_cast<char>(std::tolower(character)));
    if (normalized == "common") return Unreal::ItemRarity::Common;
    if (normalized == "uncommon") return Unreal::ItemRarity::Uncommon;
    if (normalized == "rare") return Unreal::ItemRarity::Rare;
    if (normalized == "epic") return Unreal::ItemRarity::Epic;
    if (normalized == "legendary") return Unreal::ItemRarity::Legendary;
    if (normalized == "mythic") return Unreal::ItemRarity::Mythic;
    if (normalized == "transcendent") return Unreal::ItemRarity::Transcendent;
    if (normalized == "unattainable") return Unreal::ItemRarity::Unattainable;
    return std::nullopt;
}

void printUsage(std::ostream& output, const char* executable) {
    output << "usage: " << executable << " [--smoothing FLOAT] [--vehicle-smoothing FLOAT] [--weapon-smoothing TYPE=FLOAT] [--aim-mode memory|mouse] [--mouse-degrees-per-count FLOAT] [--mouse-evdev PATH] [--item-name NAME] [--rarity RARITY] [--boxes|--chams|--no-boxes] [--menu|--no-menu] [--display-head 0..7] [--no-pause] [--debug] [--clear-aim] [--read-only] [--offset-probe] [--bone-probe] [--ignore-isabot|--exclude-isabot] [--ignore-teams] [--print-actors]\n";
    output << "  --smoothing FLOAT  divide pitch/yaw correction by FLOAT each iteration (default " << Config::DefaultSmoothing << ")\n";
    output << "  --no-aim           disable right-mouse pawn targeting for this launch\n";
    output << "  --aim-mode MODE    aim through controller memory or the guest's emulated mouse (default memory)\n";
    output << "  --mouse-degrees-per-count FLOAT  mouse-mode angular scale from 0.001 to 0.2 (default 0.05)\n";
    output << "  --mouse-evdev PATH  select a configured VM mouse when more than one relative evdev mouse exists\n";
    output << "  --vehicle-smoothing FLOAT  use FLOAT instead while the local pawn is on a vehicle\n";
    output << "  --weapon-smoothing TYPE=FLOAT  repeatable held-weapon override; defaults: sniper=1, shotgun=9\n";
    output << "  --item-name NAME   find ground pickups containing NAME and aim at the nearest while Y is held\n";
    output << "  --rarity RARITY    restrict item-name matches to RARITY or higher (Common through Unattainable)\n";
    output << "  --chams            apply the engine highlight instead of boxes\n";
    output << "  --boxes            draw retained-plane boxes (default); --no-boxes disables them\n";
    output << "  --menu             enable the Vancar-style display menu (default); --no-menu disables it; right Shift toggles visibility\n";
    output << "  --display-head N   draw on NVIDIA display head N instead of the automatically selected head\n";
    output << "  --no-pause         keep the VM running during retained-plane setup, transitions, and cleanup\n";
    output << "  --debug            print one-second box, camera, player, and delivery diagnostics\n";
    output << "  --clear-aim        clear pending controller rotation input and exit\n";
    output << "  --read-only        disable targeting, highlighting, the menu, and scanout writes\n";
    output << "  --offset-probe     inspect the saved world-offset chain once without writing guest memory\n";
    output << "  --bone-probe       resolve sample bones once and exit without writing memory\n";
    output << "  --ignore-isabot    include AI-controlled player states (default); --exclude-isabot filters them\n";
    output << "  --ignore-teams     allow aim, chams, and boxes to affect pawns on the local team\n";
    output << "  --print-actors     print every resolved pawn instead of the closest five\n";
}

std::optional<Arguments> parseArguments(int argc, char** argv, const MenuSettings& defaults) {
    Arguments arguments{};
    static_cast<MenuSettings&>(arguments) = defaults;
    bool explicitBoxes{};
    bool explicitChams{};
    bool explicitMenu{};
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--help" || argument == "-h") {
            printUsage(std::cout, argv[0]);
            return std::nullopt;
        }
        if (argument == "--clear-aim") {
            arguments.clearAim = true;
            continue;
        }
        if (argument == "--read-only") {
            arguments.readOnly = true;
            continue;
        }
        if (argument == "--no-pause") {
            arguments.noPause = true;
            continue;
        }
        if (argument == "--aim-mode" && index + 1 < argc) {
            const std::string value = argv[++index];
            if (value == "memory") arguments.aimOutputMode = AimOutputMode::Memory;
            else if (value == "mouse") arguments.aimOutputMode = AimOutputMode::Mouse;
            else {
                std::cerr << "--aim-mode must be memory or mouse\n";
                return std::nullopt;
            }
            continue;
        }
        if (argument == "--mouse-degrees-per-count" && index + 1 < argc) {
            const std::string value = argv[++index];
            const auto parsed = parseMouseDegreesPerCount(value);
            if (!parsed) {
                std::cerr << "--mouse-degrees-per-count must be between 0.001 and 0.2\n";
                return std::nullopt;
            }
            arguments.mouseDegreesPerCount = *parsed;
            continue;
        }
        if (argument == "--mouse-evdev" && index + 1 < argc) {
            arguments.mouseEvdev = argv[++index];
            if (arguments.mouseEvdev->empty()) {
                std::cerr << "--mouse-evdev cannot be empty\n";
                return std::nullopt;
            }
            continue;
        }
        if (argument == "--no-menu") {
            arguments.menuEnabled = false;
            continue;
        }
        if (argument == "--menu") {
            arguments.menuEnabled = true;
            explicitMenu = true;
            continue;
        }
        if (argument == "--display-head" && index + 1 < argc) {
            const std::string value = argv[++index];
            if (value.size() != 1 || value[0] < '0' || value[0] > '7') {
                std::cerr << "--display-head must be a number from 0 to 7\n";
                return std::nullopt;
            }
            arguments.displayHead = static_cast<unsigned>(value[0] - '0');
            continue;
        }
        if (argument == "--no-aim") {
            arguments.aimEnabled = false;
            continue;
        }
        if (argument == "--offset-probe") {
            arguments.offsetProbe = true;
            continue;
        }
        if (argument == "--bone-probe") {
            arguments.boneProbe = true;
            continue;
        }
        if (argument == "--ignore-isabot") {
            arguments.ignoreIsABot = true;
            continue;
        }
        if (argument == "--exclude-isabot") {
            arguments.ignoreIsABot = false;
            continue;
        }
        if (argument == "--ignore-teams") {
            arguments.ignoreTeams = true;
            continue;
        }
        if (argument == "--print-actors") {
            arguments.printActors = true;
            continue;
        }
        if (argument == "--chams") {
            arguments.chams = true;
            arguments.boxes = false;
            explicitChams = true;
            continue;
        }
        if (argument == "--no-chams") {
            arguments.chams = false;
            continue;
        }
        if (argument == "--boxes") {
            arguments.boxes = true;
            arguments.chams = false;
            explicitBoxes = true;
            continue;
        }
        if (argument == "--no-boxes") {
            arguments.boxes = false;
            continue;
        }
        if (argument == "--debug") {
            arguments.debug = true;
            continue;
        }
        if (argument == "--item-name" && index + 1 < argc) {
            arguments.itemName = argv[++index];
            if (arguments.itemName.empty()) {
                std::cerr << "--item-name cannot be empty\n";
                return std::nullopt;
            }
            continue;
        }
        if (argument == "--rarity" && index + 1 < argc) {
            const std::string value = argv[++index];
            arguments.rarity = parseItemRarity(value);
            if (!arguments.rarity.has_value()) {
                std::cerr << "invalid rarity: " << value << " (expected Common, Uncommon, Rare, Epic, Legendary, Mythic, Transcendent, or Unattainable)\n";
                return std::nullopt;
            }
            continue;
        }
        if (argument == "--weapon-smoothing" && index + 1 < argc) {
            const std::string value = argv[++index];
            const std::size_t separator = value.find('=');
            if (separator == std::string::npos || separator == 0 || separator + 1 >= value.size()) {
                std::cerr << "invalid weapon smoothing: " << value << " (expected TYPE=FLOAT)\n";
                return std::nullopt;
            }
            const auto category = parseWeaponCategory(std::string_view(value).substr(0, separator));
            if (!category.has_value()) {
                std::cerr << "invalid weapon category: " << value.substr(0, separator) << '\n';
                return std::nullopt;
            }
            const auto smoothing = parseSmoothingValue(std::string_view(value).substr(separator + 1));
            if (!smoothing.has_value()) {
                std::cerr << "weapon smoothing must be a finite number greater than or equal to 1: " << value << '\n';
                return std::nullopt;
            }
            arguments.weaponSmoothing[static_cast<std::size_t>(*category)] = *smoothing;
            continue;
        }
        if ((argument != "--smoothing" && argument != "--vehicle-smoothing") || index + 1 >= argc) {
            std::cerr << "unknown or incomplete argument: " << argument << '\n';
            printUsage(std::cerr, argv[0]);
            return std::nullopt;
        }

        const std::string value = argv[++index];
        const auto parsedSmoothing = parseSmoothingValue(value);
        if (!parsedSmoothing.has_value()) {
            std::cerr << argument << " must be a finite number greater than or equal to 1\n";
            return std::nullopt;
        }
        if (argument == "--smoothing") arguments.smoothing = *parsedSmoothing;
        else arguments.vehicleSmoothing = *parsedSmoothing;
    }
    if (arguments.clearAim && arguments.readOnly) {
        std::cerr << "--clear-aim and --read-only cannot be used together\n";
        return std::nullopt;
    }
    if (arguments.clearAim && arguments.boneProbe) {
        std::cerr << "--clear-aim and --bone-probe cannot be used together\n";
        return std::nullopt;
    }
    if (explicitBoxes && explicitChams) {
        std::cerr << "--chams and --boxes are alternatives and cannot be combined\n";
        return std::nullopt;
    }
    if (arguments.readOnly && (explicitBoxes || explicitMenu)) {
        std::cerr << "--read-only cannot be combined with an explicitly requested display plane or menu\n";
        return std::nullopt;
    }
    if (arguments.readOnly) {
        arguments.boxes = false;
        arguments.chams = false;
        arguments.menuEnabled = false;
        arguments.aimEnabled = false;
        arguments.debug = false;
    }
    return arguments;
}

const char* boneSourceName(Unreal::BoneArraySource source) {
    if (source == Unreal::BoneArraySource::Primary) return "mesh+0x660";
    return "mesh+0x670";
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

    if (Dtb::mapsPeImage(physicalMemory, maskedDtb, imageBase, ranges) && validProcessDtb(os, pid, maskedDtb, imageBase)) return maskedDtb;

    const auto cached = loadDtbCache();
    if (cached.has_value() && cached->processAddress == processInfo.address && cached->pid == static_cast<std::uint32_t>(pid) && cached->imageBase == imageBase && cached->reportedDtb == reportedDtb) {
        if (Dtb::mapsPeImage(physicalMemory, cached->recoveredDtb, imageBase, ranges) && validProcessDtb(os, pid, cached->recoveredDtb, imageBase)) {
            std::cerr << "reused validated cached DTB 0x" << std::hex << cached->recoveredDtb << std::dec << '\n';
            return cached->recoveredDtb;
        }
    }

    std::cerr << "reported DTB did not produce a valid PE image; scanning physical PML4 candidates\n";
    const auto candidates = Dtb::recoverPeCandidates(physicalMemory, imageBase, ranges);
    std::cerr << "found " << candidates.size() << " PE-valid DTB candidates\n";
    for (const std::uint64_t candidate : candidates) {
        if (!validProcessDtb(os, pid, candidate, imageBase)) continue;
        saveDtbCache(processInfo, imageBase, candidate);
        return candidate;
    }
    return std::nullopt;
}

std::string renderFrame(const Unreal::ActorSnapshot& snapshot, const std::optional<Unreal::AimResult>& aim, const std::optional<Unreal::HighlightResult>& highlights, const std::optional<Unreal::GroundItemSnapshot>& groundItems, std::uint64_t imageBase, const Arguments& arguments, const std::optional<std::uint64_t>& currentVehicle, const std::optional<Unreal::WeaponSnapshot>& currentWeapon, const std::optional<std::size_t>& boxCount, double pawnSmoothing, bool rightButtonDown, bool llamaButtonDown, bool itemButtonDown) {
    std::ostringstream frame;
    frame << Config::TargetProcessName << " | base=0x" << std::hex << imageBase << " world=0x" << snapshot.world << " game_state=0x" << snapshot.gameState << std::dec;
    frame << " | players=" << snapshot.reportedCount << " positioned=" << snapshot.positions.size() << " raw=" << snapshot.rawCount << " bots_filtered=" << snapshot.filteredBotCount << '\n';
    frame << "unresolved: pawn=" << snapshot.missingPawnCount << " root=" << snapshot.missingRootCount << " location=" << snapshot.invalidLocationCount << '\n';
    frame << "chams=";
    if (!arguments.chams) frame << "disabled";
    else if (arguments.readOnly) frame << "disabled (read-only)";
    else if (!highlights.has_value()) frame << "context unavailable";
    else frame << "active=" << highlights->active << " eligible=" << highlights->eligible << " applied=" << highlights->applied << " restored=" << highlights->restored << " failed=" << highlights->failed;
    frame << '\n';
    frame << "boxes=";
    if (!arguments.boxes) frame << "disabled";
    else if (!boxCount.has_value()) frame << "renderer unavailable";
    else frame << "active=" << *boxCount << " visible/occluded retained-plane";
    frame << '\n';
    frame << "ground-item=";
    if (arguments.itemName.empty()) frame << "disabled";
    else if (!groundItems.has_value()) frame << "context unavailable query=\"" << arguments.itemName << '"';
    else frame << "query=\"" << arguments.itemName << '"';
    if (!arguments.itemName.empty() && arguments.rarity.has_value()) frame << " min-rarity=" << itemRarityName(*arguments.rarity);
    if (groundItems.has_value() && !arguments.itemName.empty()) frame << " matches=" << groundItems->positions.size() << " scanned=" << groundItems->scannedActors << " pending=" << groundItems->pendingActors;
    frame << '\n';
    frame << "vehicle=";
    if (!arguments.vehicleSmoothing.has_value()) frame << "detection disabled";
    else if (!currentVehicle.has_value()) frame << "unavailable";
    else if (*currentVehicle == 0) frame << "off";
    else frame << "on actor=0x" << std::hex << *currentVehicle << std::dec;
    if (arguments.vehicleSmoothing.has_value()) frame << " vehicle-smoothing=" << std::fixed << std::setprecision(2) << *arguments.vehicleSmoothing;
    frame << '\n';
    frame << "weapon=";
    if (!hasWeaponSmoothing(arguments)) frame << "detection disabled";
    else if (!currentWeapon.has_value()) frame << "unavailable";
    else {
        if (currentWeapon->actor == 0) frame << "unarmed";
        else frame << "actor=0x" << std::hex << currentWeapon->actor << " definition=0x" << currentWeapon->definition << std::dec;
        frame << " type=" << Unreal::weaponCategoryName(currentWeapon->category);
        if (!currentWeapon->name.empty()) frame << " name=\"" << currentWeapon->name << '"';
        const auto overrideSmoothing = configuredWeaponSmoothing(arguments, currentWeapon);
        if (overrideSmoothing.has_value()) frame << " weapon-smoothing=" << std::fixed << std::setprecision(2) << *overrideSmoothing;
    }
    frame << '\n';
    frame << "aim=";
    if (arguments.readOnly) frame << "disabled (read-only)";
    else if (!aim.has_value()) frame << "context unavailable";
    else if (aim->target == 0) frame << (itemButtonDown ? "no matching ground item" : (llamaButtonDown ? "no llama" : (aim->activationDown ? "no enemy pawn" : "idle (no enemy pawn)")));
    else {
        frame << (aim->activationDown ? (aim->inputApplied ? "active" : "input failed") : "idle") << " local=0x" << std::hex << aim->localPawn << " target=0x" << aim->target << std::dec;
        if (aim->targetBone == -3) frame << " type=ground-item";
        else if (aim->targetBone == -2) frame << " type=llama";
        else frame << " teams=" << static_cast<unsigned int>(aim->localTeam) << "->" << static_cast<unsigned int>(aim->targetTeam) << " bone=" << aim->targetBone;
        frame << " distance=" << std::fixed << std::setprecision(1) << aim->targetDistanceMeters << "m fov_delta=" << std::setprecision(2) << aim->angularDistance;
        frame << " camera=(" << aim->cameraPitch << ',' << aim->cameraYaw << ") desired=(" << aim->desiredPitch << ',' << aim->desiredYaw << ") output=(" << aim->outputPitch << ',' << aim->outputYaw << ')';
    }
    frame << " activation=right-click:" << (rightButtonDown ? "down" : "up") << " llama-U:" << (llamaButtonDown ? "down" : "up") << " item-Y:" << (itemButtonDown ? "down" : "up") << " mode=" << (arguments.aimOutputMode == AimOutputMode::Memory ? "memory" : "mouse") << " smoothing=" << std::fixed << std::setprecision(2) << ((llamaButtonDown || itemButtonDown) ? 1.0 : pawnSmoothing) << '\n';
    std::vector<const Unreal::ActorPosition*> positions;
    positions.reserve(snapshot.positions.size());
    for (const Unreal::ActorPosition& position : snapshot.positions) {
        if (position.actor != snapshot.localPawn) positions.push_back(&position);
    }
    if (snapshot.hasLocalPosition) {
        std::sort(positions.begin(), positions.end(), [&snapshot](const Unreal::ActorPosition* left, const Unreal::ActorPosition* right) {
            const double leftDistance = std::hypot(std::hypot(left->x - snapshot.localX, left->y - snapshot.localY), left->z - snapshot.localZ);
            const double rightDistance = std::hypot(std::hypot(right->x - snapshot.localX, right->y - snapshot.localY), right->z - snapshot.localZ);
            return leftDistance < rightDistance;
        });
    }
    const std::size_t displayedCount = arguments.printActors ? positions.size() : std::min<std::size_t>(5, positions.size());
    frame << std::left << std::setw(7) << "INDEX" << std::setw(19) << "PAWN" << std::right << std::setw(7) << "TEAM" << std::setw(12) << "DIST(m)" << std::setw(16) << "X" << std::setw(16) << "Y" << std::setw(16) << "Z" << '\n';

    for (std::size_t index = 0; index < displayedCount; ++index) {
        const auto& position = *positions[index];
        const double distanceMeters = snapshot.hasLocalPosition ? std::hypot(std::hypot(position.x - snapshot.localX, position.y - snapshot.localY), position.z - snapshot.localZ) / 100.0 : 0.0;
        frame << std::left << std::setw(7) << index << "0x" << std::right << std::hex << std::setw(16) << std::setfill('0') << position.actor << std::setfill(' ') << std::dec;
        frame << std::right << std::setw(7) << static_cast<unsigned int>(position.team) << std::fixed << std::setprecision(1) << std::setw(12) << distanceMeters;
        frame << std::setprecision(3) << std::setw(16) << position.x << std::setw(16) << position.y << std::setw(16) << position.z << '\n';
    }
    return frame.str();
}

struct BoxDebugCounters {
    std::uint64_t actorRefreshes{};
    std::uint64_t actorRefreshFailures{};
    std::uint64_t targetRebuilds{};
    std::uint64_t anchorRefreshes{};
    std::uint64_t anchorRefreshFailures{};
    std::uint64_t projectionFrames{};
    std::uint64_t cameraFailures{};
    std::uint64_t emptyFramesWithTargets{};
    std::uint64_t previousSubmitted{};
    std::uint64_t previousDropped{};
};

void printBoxDebug(const Unreal::ActorSnapshot& snapshot,
                   const Unreal::BoxProjectionDebug& projection,
                   BoxDebugCounters& counters,
                   const BoxOverlay& overlay) {
    const std::uint64_t submitted = overlay.submittedFrames();
    const std::uint64_t dropped = overlay.droppedFrames();
    std::cout << "\n[box-debug] actor_refresh=" << counters.actorRefreshes
              << " actor_fail=" << counters.actorRefreshFailures
              << " target_rebuild=" << counters.targetRebuilds
              << " anchor_refresh=" << counters.anchorRefreshes
              << " anchor_fail=" << counters.anchorRefreshFailures
              << " projection_frames=" << counters.projectionFrames
              << " camera_fail=" << counters.cameraFailures
              << " empty_with_targets=" << counters.emptyFramesWithTargets
              << " submitted=" << (submitted - counters.previousSubmitted)
              << " retained_dropped=" << (dropped - counters.previousDropped) << '\n';
    std::cout << "[box-debug] snapshot raw=" << snapshot.rawCount
              << " reported=" << snapshot.reportedCount
              << " positioned=" << snapshot.positions.size()
              << " targets=" << projection.targetCount
              << " projected=" << projection.projectedCount
              << " world_seconds=" << std::fixed << std::setprecision(6)
              << snapshot.worldSeconds << '\n';
    std::cout << "[box-debug] camera=" << (projection.cameraValid ? "valid" : "INVALID")
              << " location=(" << std::setprecision(3)
              << projection.cameraX << ',' << projection.cameraY << ','
              << projection.cameraZ << ") rotation=("
              << projection.cameraPitch << ',' << projection.cameraYaw
              << ") fov=" << projection.cameraFov << '\n';

    for (const Unreal::PlayerBoxDebug& player : projection.players) {
        const auto position = std::find_if(
            snapshot.positions.begin(), snapshot.positions.end(),
            [&player](const Unreal::ActorPosition& candidate) {
                return candidate.actor == player.actor;
            });
        std::cout << "[box-player] actor=0x" << std::hex << player.actor
                  << " root=0x" << player.root << " mesh=0x" << player.mesh
                  << std::dec;
        if (position != snapshot.positions.end()) {
            const double renderAge = snapshot.worldSeconds -
                static_cast<double>(position->lastRenderTime);
            std::cout << " team=" << static_cast<unsigned int>(position->team)
                      << " raw=(" << std::fixed << std::setprecision(3)
                      << position->x << ',' << position->y << ',' << position->z
                      << ") render_age=" << std::setprecision(6) << renderAge;
        } else {
            std::cout << " raw=missing";
        }
        std::cout << " anchor=(" << std::fixed << std::setprecision(3)
                  << player.rootX << ',' << player.rootY << ',' << player.rootZ
                  << ") min_depth=" << player.minimumDepth
                  << " visible=" << (player.visible ? "yes" : "no");
        if (player.projected) {
            std::cout << " box=(" << player.box.x << ',' << player.box.y << ','
                      << player.box.width << ',' << player.box.height << ')';
        } else {
            std::cout << " rejected="
                      << Unreal::boxProjectionFailureName(player.failure);
        }
        std::cout << '\n';
    }
    std::cout << std::flush;

    counters.actorRefreshes = 0;
    counters.actorRefreshFailures = 0;
    counters.targetRebuilds = 0;
    counters.anchorRefreshes = 0;
    counters.anchorRefreshFailures = 0;
    counters.projectionFrames = 0;
    counters.cameraFailures = 0;
    counters.emptyFramesWithTargets = 0;
    counters.previousSubmitted = submitted;
    counters.previousDropped = dropped;
}

}

int main(int argc, char** argv) {
    const std::filesystem::path menuConfigPath = defaultMenuSettingsPath();
    MenuSettings persistentSettings;
    std::vector<std::string> configWarnings;
    std::string configError;
    if (!loadMenuSettings(menuConfigPath, persistentSettings, configWarnings, configError)) std::cerr << "menu config: " << configError << '\n';
    for (const std::string& warning : configWarnings) std::cerr << "menu config: " << warning << '\n';
    auto arguments = parseArguments(argc, argv, persistentSettings);
    if (!arguments.has_value()) return argc > 1 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") ? 0 : 2;

    if (Config::TargetProcessName.empty()) {
        std::cerr << "TargetProcessName is empty; set it in src/Config.hpp before running\n";
        return 2;
    }

    GuestPhysicalMemory physicalMemory;
    Dtb::PhysicalRanges physicalRanges;
    WindowsKernel os;
    std::string attachmentError;
    if (!Winshipping::attachWindowsKernel(std::string(Config::QemuTarget), physicalMemory, physicalRanges, os, attachmentError)) {
        std::cerr << "could not attach to Windows guest: " << attachmentError << '\n';
        return 1;
    }

    std::vector<WindowsProcessInfo> matchingProcesses;
    os.process_info_list_callback([&](WindowsProcessInfo info) {
        if (windowsProcessNameMatches(info.name, Config::TargetProcessName)) matchingProcesses.push_back(std::move(info));
        return true;
    });
    std::vector<WindowsProcessInfo> gameProcesses;
    for (const auto &candidate : matchingProcesses) {
        const auto foundBase = discoverImageBase(os, candidate, physicalMemory, Dtb::mask(candidate.dtb1), physicalRanges);
        if (!foundBase) continue;
        const auto candidateDtb = configureDtb(os, candidate, physicalMemory, *foundBase, physicalRanges);
        if (!candidateDtb) continue;
        WindowsProcessInfo corrected = candidate;
        corrected.dtb1 = *candidateDtb;
        corrected.dtb2 = Address_INVALID;
        GuestProcess probe;
        if (os.process_by_info(corrected, &probe) == 0 && Winshipping::matchesProcessImage(os, candidate, probe, *foundBase, Config::TargetProcessName)) gameProcesses.push_back(candidate);
    }
    matchingProcesses = std::move(gameProcesses);
    if (matchingProcesses.size() != 1) {
        std::cerr << "Windows process " << Config::TargetProcessName << " was not found unambiguously (validated game-process matches=" << matchingProcesses.size() << ")\n";
        return 1;
    }
    const WindowsProcessInfo processInfo = matchingProcesses.front();

    std::uint64_t imageBase = Config::ExpectedImageBase;
    const std::uint64_t maskedDtb = Dtb::mask(processInfo.dtb1);
    const auto discoveredBase = discoverImageBase(os, processInfo, physicalMemory, maskedDtb, physicalRanges);
    if (discoveredBase.has_value()) imageBase = *discoveredBase;

    const auto dtb = configureDtb(os, processInfo, physicalMemory, imageBase, physicalRanges);
    if (!dtb.has_value()) {
        std::cerr << "no PE-valid DTB candidate produced a readable target image\n";
        return 1;
    }

    WindowsProcessInfo correctedInfo{};
    if (os.process_info_by_pid(processInfo.pid, &correctedInfo) != 0) {
        std::cerr << "target process disappeared during DTB recovery\n";
        return 1;
    }
    correctedInfo.dtb1 = *dtb;
    correctedInfo.dtb2 = Address_INVALID;

    GuestProcess process;
    if (os.process_by_info(correctedInfo, &process) != 0) {
        std::cerr << "could not create the corrected target process memory view\n";
        return 1;
    }

    std::cout << "attached to " << Config::TargetProcessName << " (PID " << correctedInfo.pid << ", base 0x" << std::hex << imageBase << ", DTB 0x" << *dtb << std::dec << ")\n";
    if (arguments->offsetProbe) return OffsetProbe::run(process, imageBase, std::cout) ? 0 : 1;
    if (arguments->boneProbe) {
        for (int attempt = 0; attempt < 100; ++attempt) {
            const auto snapshot = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
            if (!snapshot.has_value()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            const auto bones = Unreal::probeBones(process, *snapshot);
            if (bones.empty()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            for (const Unreal::BoneSnapshot& boneSnapshot : bones) {
                std::cout << "pawn=0x" << std::hex << boneSnapshot.actor << " mesh=0x" << boneSnapshot.mesh << " array=0x" << boneSnapshot.boneArray << std::dec;
                std::cout << " source=" << boneSourceName(boneSnapshot.source) << " count=" << boneSnapshot.reportedCount << " samples=" << boneSnapshot.positions.size();
                std::cout << " actor=(" << std::fixed << std::setprecision(3) << boneSnapshot.actorX << ", " << boneSnapshot.actorY << ", " << boneSnapshot.actorZ << ")\n";
                for (const Unreal::BonePosition& position : boneSnapshot.positions) {
                    std::cout << "  bone[" << position.index << "] = (" << std::fixed << std::setprecision(3) << position.x << ", " << position.y << ", " << position.z << ")\n";
                }
            }
            return 0;
        }
        std::cerr << "could not resolve a plausible bone array\n";
        return 1;
    }
    if (arguments->clearAim) {
        for (int attempt = 0; attempt < 100; ++attempt) {
            const auto snapshot = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
            if (snapshot.has_value() && Unreal::clearAimOffsets(process, snapshot->world)) {
                std::cout << "cleared pending controller rotation input\n";
                return 0;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::cerr << "could not resolve the local controller to clear rotation input\n";
        return 1;
    }
    GuestKeyboard keyboard;
    if (os.keyboard(&keyboard) != 0) {
        std::cerr << "could not resolve the Windows guest keyboard/mouse-button state\n";
        return 1;
    }
    GuestCursor cursor;
    const bool cursorAvailable = arguments->menuEnabled && os.cursor(&cursor) == 0;
    Winshipping::Ui::ControlMenu menu;
    Winshipping::Ui::MenuInputState menuInput;
    const auto persistMenu = [&]() {
        std::string error;
        if (!saveMenuSettingsAtomic(menuConfigPath, persistentSettings, error)) std::cerr << "could not save menu settings: " << error << '\n';
    };
    constexpr int RightMouseButton = 0x02;
    constexpr int LlamaAimKey = 0x55;
    constexpr int GroundItemAimKey = 0x59;
    BoxOverlay boxOverlay;
    std::optional<std::size_t> boxCount;
    if (arguments->boxes || arguments->menuEnabled) {
        auto access = std::make_shared<Tu104KernelAccess>();
        access->nvidiaModule = [&os]() -> std::optional<Tu104KernelModule> {
            WindowsModuleInfo module{};
            if (os.module_by_name(ConstBytes("nvlddmkm.sys"), &module) != 0) return std::nullopt;
            return Tu104KernelModule{module.base, module.size};
        };
        access->read = [&os](std::uint64_t address, std::vector<std::uint8_t> &bytes) {
            return !bytes.empty() && os.read(address, MutableBytes(bytes)) == 0;
        };
        access->readList = [&os](const std::vector<Tu104KernelRead> &requests) {
            std::vector<ReadRequest> reads;
            reads.reserve(requests.size());
            for (const auto &request : requests) {
                if (!request.bytes || !request.size) return false;
                reads.push_back(ReadRequest{request.address, MutableBytes(request.bytes, request.size)});
            }
            return reads.empty() || os.readBatch(MutableReadRequests(reads)) == 0;
        };
        if (!boxOverlay.start(std::string(Config::QemuTarget), std::move(access), arguments->displayHead, arguments->noPause)) {
            std::cerr << "could not start the retained display plane\n";
            return 1;
        }
    }
    std::cout << "\x1B[2J\x1B[H";
    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);
    const auto start = std::chrono::steady_clock::now();
    auto nextDisplay = start;
    auto nextActorRefresh = start;
    auto nextBoxAnchorRefresh = start;
    auto nextBoxRefresh = start;
    auto nextBoxDebug = start + std::chrono::seconds(1);
    auto nextHighlightRefresh = start;
    auto nextVehicleStateRefresh = start;
    auto nextWeaponStateRefresh = start;
    auto lastActorRefresh = start;
    auto nextMouseOpenRetry = start;
    std::uint64_t lastWorld = 0;
    enum class SpecialAimMode {
        None,
        Pawn,
        Llama,
        GroundItem
    };
    SpecialAimMode specialAimMode = SpecialAimMode::None;
    AimOutputMode activeAimOutputMode = arguments->aimOutputMode;
    EvdevMouse evdevMouse;
    MouseMotion mouseMotion;
    std::string lastMouseError;
    bool memoryAimTouched{};
    std::optional<Unreal::ActorSnapshot> snapshot;
    std::optional<Unreal::AimResult> aim;
    std::optional<Unreal::HighlightResult> highlights;
    std::optional<Unreal::GroundItemSnapshot> groundItems;
    std::optional<std::uint64_t> currentVehicle;
    std::optional<Unreal::WeaponSnapshot> currentWeapon;
    std::vector<Unreal::PlayerBoxTarget> boxTargets;
    Unreal::BoxProjectionDebug boxProjectionDebug;
    BoxDebugCounters boxDebugCounters;
    while (!stopRequested) {
        GuestKeyboardState keyboardState;
        const bool hasKeyboardState = keyboard.state(&keyboardState) == 0;
        const auto now = std::chrono::steady_clock::now();
        if (arguments->menuEnabled) {
            menuInput.down.fill(0);
            if (hasKeyboardState) {
                for (unsigned key = 0; key < menuInput.down.size(); ++key) menuInput.down[key] = keyboardState.is_down(static_cast<int>(key)) ? 1 : 0;
            }
            menuInput.pointerAvailable = false;
            GuestCursorPosition pointer{};
            if (cursorAvailable && cursor.position(&pointer) == 0) {
                menuInput.pointerX = pointer.x;
                menuInput.pointerY = pointer.y;
                menuInput.pointerAvailable = true;
            }
            menu.update(menuInput, boxOverlay.viewport().value_or(OverlayViewport{1920, 1080}), now, *arguments, persistentSettings, persistMenu);
        }
        if (activeAimOutputMode != arguments->aimOutputMode) {
            if (specialAimMode == SpecialAimMode::Pawn && snapshot) Unreal::aimAtNearestPawn(process, *snapshot, arguments->smoothing, false, arguments->ignoreTeams);
            else if (specialAimMode == SpecialAimMode::Llama && snapshot) Unreal::aimAtNearestLlama(process, *snapshot, false);
            else if (specialAimMode == SpecialAimMode::GroundItem && snapshot) Unreal::aimAtNearestGroundItem(process, *snapshot, groundItems.value_or(Unreal::GroundItemSnapshot{}), false);
            specialAimMode = SpecialAimMode::None;
            mouseMotion.reset();
            activeAimOutputMode = arguments->aimOutputMode;
        }
        if (arguments->aimOutputMode == AimOutputMode::Mouse && evdevMouse.path().empty() && now >= nextMouseOpenRetry) {
            std::string error;
            if (evdevMouse.openForDomain(std::string(Config::QemuTarget), arguments->mouseEvdev, error)) {
                std::cerr << "guest mouse input: " << evdevMouse.path() << '\n';
                lastMouseError.clear();
            } else {
                if (error != lastMouseError) std::cerr << "guest mouse input unavailable: " << error << '\n';
                lastMouseError = error;
                nextMouseOpenRetry = now + std::chrono::seconds(2);
            }
        }
        const bool featureInputSuppressed = menu.visible();
        const bool rightButtonDown = !featureInputSuppressed && (hasKeyboardState ? keyboardState.is_down(RightMouseButton) : keyboard.is_down(RightMouseButton));
        const bool llamaButtonDown = !featureInputSuppressed && (hasKeyboardState ? keyboardState.is_down(LlamaAimKey) : keyboard.is_down(LlamaAimKey));
        const bool itemButtonDown = !featureInputSuppressed && !arguments->itemName.empty() && (hasKeyboardState ? keyboardState.is_down(GroundItemAimKey) : keyboard.is_down(GroundItemAimKey));
        double pawnSmoothing = effectivePawnSmoothing(*arguments, currentVehicle, currentWeapon);
        bool actorRefreshed = false;
        if (!snapshot.has_value() || now >= nextActorRefresh) {
            if (arguments->debug) ++boxDebugCounters.actorRefreshes;
            const auto refreshed = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
            if (refreshed.has_value()) {
                if (snapshot.has_value() && lastWorld != 0 && refreshed->world != lastWorld) {
                    if (specialAimMode == SpecialAimMode::Pawn) Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, false, arguments->ignoreTeams);
                    else if (specialAimMode == SpecialAimMode::Llama) Unreal::aimAtNearestLlama(process, *snapshot, false);
                    else if (specialAimMode == SpecialAimMode::GroundItem) Unreal::aimAtNearestGroundItem(process, *snapshot, groundItems.value_or(Unreal::GroundItemSnapshot{}), false);
                    groundItems.reset();
                    highlights.reset();
                    currentVehicle.reset();
                    currentWeapon.reset();
                    nextVehicleStateRefresh = now;
                    nextWeaponStateRefresh = now;
                    specialAimMode = SpecialAimMode::None;
                    mouseMotion.reset();
                }
                snapshot = std::move(*refreshed);
                lastWorld = snapshot->world;
                lastActorRefresh = now;
                actorRefreshed = true;
            } else {
                if (arguments->debug) ++boxDebugCounters.actorRefreshFailures;
                if (snapshot.has_value() && now - lastActorRefresh >= Config::ActorSnapshotExpiry) {
                if (specialAimMode == SpecialAimMode::Pawn) Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, false, arguments->ignoreTeams);
                else if (specialAimMode == SpecialAimMode::Llama) Unreal::aimAtNearestLlama(process, *snapshot, false);
                else if (specialAimMode == SpecialAimMode::GroundItem) Unreal::aimAtNearestGroundItem(process, *snapshot, groundItems.value_or(Unreal::GroundItemSnapshot{}), false);
                snapshot.reset();
                aim.reset();
                currentVehicle.reset();
                currentWeapon.reset();
                nextVehicleStateRefresh = now;
                nextWeaponStateRefresh = now;
                specialAimMode = SpecialAimMode::None;
                mouseMotion.reset();
                }
            }
            nextActorRefresh = now + Config::ActorRefreshInterval;
        }

        if (arguments->boxes && actorRefreshed && snapshot.has_value()) {
            boxTargets = Unreal::playerBoxTargets(
                process, *snapshot, boxTargets, arguments->ignoreTeams);
            if (arguments->debug) ++boxDebugCounters.targetRebuilds;
            nextBoxAnchorRefresh = now + Config::BoxAnchorRefreshInterval;
        } else if (arguments->boxes && snapshot.has_value() &&
                   now >= nextBoxAnchorRefresh) {
            const bool refreshed = Unreal::refreshPlayerBoxTargets(
                process, boxTargets, snapshot->worldSeconds);
            if (arguments->debug) {
                ++boxDebugCounters.anchorRefreshes;
                if (!refreshed) ++boxDebugCounters.anchorRefreshFailures;
            }
            nextBoxAnchorRefresh = now + Config::BoxAnchorRefreshInterval;
        }
        if (boxOverlay.running() && now >= nextBoxRefresh) {
            const auto viewport = boxOverlay.viewport();
            if (!viewport) {
                boxCount.reset();
                if (!boxOverlay.running()) {
                    std::cerr << "\nretained display plane stopped unexpectedly\n";
                    stopRequested = 1;
                }
            } else {
                const std::vector<Unreal::PlayerBox> boxes = arguments->boxes && snapshot.has_value() ? Unreal::projectPlayerBoxes(process, *snapshot, boxTargets, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height), arguments->debug ? &boxProjectionDebug : nullptr) : std::vector<Unreal::PlayerBox>{};
                if (arguments->debug && arguments->boxes && snapshot.has_value()) {
                    ++boxDebugCounters.projectionFrames;
                    if (!boxProjectionDebug.cameraValid) ++boxDebugCounters.cameraFailures;
                    if (!boxTargets.empty() && boxes.empty()) ++boxDebugCounters.emptyFramesWithTargets;
                }
                if (!boxOverlay.submit(boxes, arguments->menuEnabled ? &menu.frame() : nullptr, arguments->visibleColor, arguments->occludedColor)) {
                    std::cerr << "\nretained display plane stopped unexpectedly\n";
                    stopRequested = 1;
                } else boxCount = boxes.size();
            }
            nextBoxRefresh = now + Config::BoxRefreshInterval;
        }

        if (snapshot.has_value()) {
            if (arguments->vehicleSmoothing.has_value() && now >= nextVehicleStateRefresh) {
                currentVehicle = Unreal::currentVehicle(process, *snapshot);
                nextVehicleStateRefresh = now + Config::VehicleStateRefreshInterval;
            }
            if (hasWeaponSmoothing(*arguments) && now >= nextWeaponStateRefresh) {
                currentWeapon = Unreal::currentWeapon(process, *snapshot);
                nextWeaponStateRefresh = now + Config::WeaponStateRefreshInterval;
            }
            pawnSmoothing = effectivePawnSmoothing(*arguments, currentVehicle, currentWeapon);
            if (now >= nextHighlightRefresh) {
                highlights = Unreal::updatePlayerHighlights(process, *snapshot, arguments->chams && !arguments->readOnly, arguments->ignoreTeams);
                nextHighlightRefresh = now + Config::HighlightRefreshInterval;
            }
            if (actorRefreshed && !arguments->itemName.empty()) groundItems = Unreal::findGroundItems(process, *snapshot, arguments->itemName, arguments->rarity);

            SpecialAimMode requestedMode = SpecialAimMode::None;
            if (!arguments->readOnly && arguments->groundItemAimEnabled && itemButtonDown && groundItems.has_value()) requestedMode = SpecialAimMode::GroundItem;
            else if (!arguments->readOnly && arguments->llamaAimEnabled && llamaButtonDown) requestedMode = SpecialAimMode::Llama;
            else if (!arguments->readOnly && arguments->aimEnabled && rightButtonDown) requestedMode = SpecialAimMode::Pawn;

            if (requestedMode != specialAimMode) {
                if (specialAimMode == SpecialAimMode::Pawn) aim = Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, false, arguments->ignoreTeams);
                else if (specialAimMode == SpecialAimMode::Llama) aim = Unreal::aimAtNearestLlama(process, *snapshot, false);
                else if (specialAimMode == SpecialAimMode::GroundItem) aim = Unreal::aimAtNearestGroundItem(process, *snapshot, groundItems.value_or(Unreal::GroundItemSnapshot{}), false);
                specialAimMode = requestedMode;
                mouseMotion.reset();
            }

            const bool writeMemory = arguments->aimOutputMode == AimOutputMode::Memory;
            if (specialAimMode == SpecialAimMode::GroundItem) aim = Unreal::aimAtNearestGroundItem(process, *snapshot, *groundItems, true, writeMemory);
            else if (specialAimMode == SpecialAimMode::Llama) aim = Unreal::aimAtNearestLlama(process, *snapshot, true, writeMemory);
            else if (specialAimMode == SpecialAimMode::Pawn) aim = Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, true, arguments->ignoreTeams, writeMemory);
            else if (!aim.has_value() || aim->activationDown) {
                aim = Unreal::AimResult{false, true, snapshot->localPawn, 0, snapshot->localTeam, 0xFF, -1, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
            }
            if (specialAimMode != SpecialAimMode::None && writeMemory) memoryAimTouched = true;
            if (specialAimMode != SpecialAimMode::None && !writeMemory && aim && aim->target && aim->activationDown) {
                if (evdevMouse.path().empty()) {
                    aim->inputApplied = false;
                    mouseMotion.reset();
                } else {
                    const MouseCounts counts = mouseMotion.step(aim->outputPitch, aim->outputYaw, arguments->mouseDegreesPerCount);
                    std::string error;
                    aim->inputApplied = evdevMouse.sendRelative(counts.x, counts.y, error);
                    if (!aim->inputApplied) {
                        mouseMotion.reset();
                        if (error != lastMouseError) std::cerr << "guest mouse input failed: " << error << '\n';
                        lastMouseError = error;
                    } else lastMouseError.clear();
                }
            } else if (!writeMemory) mouseMotion.reset();
        }

        if (arguments->debug && snapshot.has_value() && now >= nextBoxDebug) {
            printBoxDebug(*snapshot, boxProjectionDebug, boxDebugCounters,
                          boxOverlay);
            nextBoxDebug = now + std::chrono::seconds(1);
        }

        if (!arguments->debug && now >= nextDisplay && snapshot.has_value()) {
            std::cout << "\r\x1B[H" << renderFrame(*snapshot, aim, highlights, groundItems, imageBase, *arguments, currentVehicle, currentWeapon, boxCount, pawnSmoothing, rightButtonDown, llamaButtonDown, itemButtonDown) << "\x1B[J" << std::flush;
            nextDisplay = now + Config::DisplayInterval;
        } else if (!arguments->debug && now >= nextDisplay) {
            std::cout << "\r\x1B[H" << Config::TargetProcessName << " | actor snapshot unavailable\n\x1B[J" << std::flush;
            nextDisplay = now + Config::DisplayInterval;
        }
        auto loopInterval = std::chrono::duration_cast<std::chrono::microseconds>(
            specialAimMode == SpecialAimMode::None ? Config::IdleLoopInterval : Config::ActiveLoopInterval);
        if (boxOverlay.running()) loopInterval = std::min(loopInterval, Config::BoxRefreshInterval);
        std::this_thread::sleep_for(loopInterval);
    }
    if (!arguments->readOnly && memoryAimTouched && lastWorld != 0) Unreal::clearAimOffsets(process, lastWorld);
    if (!arguments->readOnly) {
        const Unreal::HighlightResult restored = Unreal::restorePlayerHighlights(process);
        std::cout << "\nrestored player highlights=" << restored.restored << " failed=" << restored.failed << '\n';
    }
    boxOverlay.stop();
    std::cout << '\n';
    return 0;
}
