#include "Config.hpp"
#include "math/Finite.hpp"
#include "chests/BuriedChestScanner.hpp"
#include "chests/LootChestOverlay.hpp"
#include "chests/PossibleSiteOverlay.hpp"
#include "platform/pc/BoxOverlay.hpp"
#include "platform/pc/Config.hpp"
#include "app/MenuSettings.hpp"
#include "app/RefreshRate.hpp"
#include "aim/AimBonePolicy.hpp"
#include "aim/AimFov.hpp"
#include "items/ItemRarityFilter.hpp"
#include "items/ItemBlacklist.hpp"
#include "platform/pc/GameAttachment.hpp"
#include "platform/pc/memory/Dtb.hpp"
#include "platform/pc/memory/NativeMemory.hpp"
#include "platform/pc/memory/WindowsAttach.hpp"
#include "platform/pc/diagnostics/OffsetProbe.hpp"
#include "platform/pc/diagnostics/KeyboardProbe.hpp"
#include "input/AimKey.hpp"
#include "platform/pc/InputBackend.hpp"
#include "overlay/Color.hpp"
#include "overlay/PlayerColor.hpp"
#include "ui/ControlMenu.hpp"
#include "ui/ItemOverlay.hpp"
#include "ui/WorldObjectOverlay.hpp"
#include "world/WorldObjectScanner.hpp"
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
    bool boxProbe{};
    bool keyboardProbe{};
    bool boneProbe{};
    bool llamaProbe{};
    bool chestProbe{};
    bool itemProbe{};
    bool worldObjectProbe{};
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
    if (consumed != value.size() || !Winshipping::Math::isFinite(parsed) || parsed < 1.0) return std::nullopt;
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
    if (consumed != value.size() || !Winshipping::Math::isFinite(parsed) || parsed < 0.001 || parsed > 0.2) return std::nullopt;
    return parsed;
}

std::optional<double> parseHeadAimRange(std::string_view value) {
    std::size_t consumed{};
    double parsed{};
    try {
        parsed = std::stod(std::string(value), &consumed);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    if (consumed != value.size() || !Winshipping::Math::isFinite(parsed) || parsed < 0.0 || parsed > Config::MaximumHeadAimRangeMeters) return std::nullopt;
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

void printUsage(std::ostream& output, const char* executable) {
    output << "usage: " << executable << " [--smoothing FLOAT] [--aim-fov 1..360] [--fov-circle|--no-fov-circle] [--ignore-downed|--include-downed] [--headshot-range METERS] [--vehicle-smoothing FLOAT] [--weapon-smoothing TYPE=FLOAT] [--shotgun-head-aim|--no-shotgun-head-aim] [--aim-mode memory|mouse] [--mouse-degrees-per-count FLOAT] [--mouse-evdev PATH] [--items|--no-items] [--item-ammo|--no-item-ammo] [--item-rarity LEVEL] [--item-exclude-selected-rarity-weapons|--no-item-exclude-selected-rarity-weapons] [--item-distance METERS] [--chests|--no-chests] [--chest-distance METERS] [--vending-machines|--no-vending-machines] [--vending-rarity LEVEL] [--vending-distance METERS] [--closest-vehicle|--no-closest-vehicle] [--boxes|--no-boxes] [--bones|--no-bones] [--llamas|--no-llamas] [--debug-chest-sites|--no-debug-chest-sites] [--menu|--no-menu] [--display-head 0..7] [--no-pause] [--debug] [--clear-aim] [--read-only] [--offset-probe] [--bone-probe] [--llama-probe] [--chest-probe] [--item-probe] [--world-object-probe] [--ignore-isabot|--exclude-isabot] [--ignore-teams] [--print-actors]\n";
    output << "  --smoothing FLOAT  divide pitch/yaw correction by FLOAT each iteration (default " << Config::DefaultSmoothing << ")\n";
    output << "  --headshot-range METERS  request the head through this distance, then torso; 0 requests torso at all distances (default 50)\n";
    output << "  --aim-fov DEGREES  full aim cone width from 1 to 360 degrees (default 60)\n";
    output << "  --fov-circle       show the aim cone boundary on the overlay; --no-fov-circle hides it (default)\n";
    output << "  --no-aim           disable aim-key pawn targeting for this launch\n";
    output << "  --aim-mode MODE    aim through controller memory or the guest's emulated mouse (default memory)\n";
    output << "  --mouse-degrees-per-count FLOAT  mouse-mode angular scale from 0.001 to 0.2 (default 0.05)\n";
    output << "  --mouse-evdev PATH  select a configured VM mouse when more than one relative evdev mouse exists\n";
    output << "  --vehicle-smoothing FLOAT  use FLOAT instead while the local pawn is on a vehicle\n";
    output << "  --weapon-smoothing TYPE=FLOAT  repeatable held-weapon override; defaults: sniper=1, shotgun=9\n";
    output << "  --shotgun-head-aim  request the head with a held shotgun regardless of the general head range (default off)\n";
    output << "  --items            show ground-loot icons with rarity backgrounds; --no-items disables them (default)\n";
    output << "  O                  blacklist the loot icon nearest the crosshair; remove items in the Blacklist menu tab\n";
    output << "  --item-ammo        include loose ammunition in ground-loot markers; --no-item-ammo excludes it (default)\n";
    output << "  --item-rarity LEVEL  minimum ground-loot rarity: all, common, uncommon, rare, epic, legendary, mythic, transcendent, or unattainable (default all)\n";
    output << "  --item-exclude-selected-rarity-weapons  hide weapons exactly at the selected minimum rarity; higher rarities and non-weapons remain visible\n";
    output << "  --item-distance METERS  maximum loot-overlay distance, 0 to 1000 (default 75)\n";
    output << "  --chests           show unopened chest markers; --no-chests disables them (default)\n";
    output << "  --chest-distance METERS  maximum chest marker distance, 0 to 1000 (default 100)\n";
    output << "  --vending-machines  show vending-machine markers; --no-vending-machines disables them (default)\n";
    output << "  --vending-rarity LEVEL  minimum vending tier: all, common, uncommon, rare, epic, legendary, mythic, transcendent, or unattainable (default all)\n";
    output << "  --vending-distance METERS  maximum vending marker distance, 0 to 1000 (default 150)\n";
    output << "  --closest-vehicle  show the nearest vehicle marker; --no-closest-vehicle disables it (default)\n";
    output << "  --boxes            draw retained-plane boxes (default); --no-boxes disables them\n";
    output << "  --bones            draw player skeletons with the box colors; --no-bones disables them (default)\n";
    output << "  --llamas           show projected loot-llama markers; --no-llamas disables them (default)\n";
    output << "  --debug-chest-sites  mark possible buried-chest spawner sites; --no-debug-chest-sites disables them (default)\n";
    output << "  --menu             enable the display menu (default); --no-menu disables it; right Shift toggles visibility\n";
    output << "  --display-head N   draw on NVIDIA display head N instead of the automatically selected head\n";
    output << "  --no-pause         keep the VM running during retained-plane setup, transitions, and cleanup\n";
    output << "  --debug            print one-second box, camera, player, and delivery diagnostics\n";
    output << "  --clear-aim        clear pending controller rotation input and exit\n";
    output << "  --read-only        disable targeting, the menu, and scanout writes\n";
    output << "  --offset-probe     inspect the saved world-offset chain once without writing guest memory\n";
    output << "  --box-probe        inspect player positions and box projection once without writing guest memory\n";
    output << "  --bone-probe       resolve sample bones once and exit without writing memory\n";
    output << "  --llama-probe      explain llama candidate filtering once without writing memory\n";
    output << "  --chest-probe      inspect live chest classes and projection without writing memory\n";
    output << "  --keyboard-probe   monitor guest Right Shift and arrow key state for 15 seconds\n";
    output << "  --item-probe       sample ground-item tracking and projection without writing memory\n";
    output << "  --world-object-probe  scan vending machines and vehicles once without writing memory\n";
    output << "  --ignore-isabot    include AI-controlled player states (default); --exclude-isabot filters them\n";
    output << "  --ignore-teams     allow aim, boxes, and skeletons to affect pawns on the local team\n";
    output << "  --ignore-downed    exclude downed or knocked pawns from aim assist\n";
    output << "  --print-actors     print every resolved pawn instead of the closest five\n";
}

std::optional<Arguments> parseArguments(int argc, char** argv, const MenuSettings& defaults) {
    Arguments arguments{};
    static_cast<MenuSettings&>(arguments) = defaults;
    bool explicitBoxes{};
    bool explicitBones{};
    bool explicitLlamas{};
    bool explicitChestSites{};
    bool explicitChests{};
    bool explicitItems{};
    bool explicitVending{};
    bool explicitClosestVehicle{};
    bool explicitMenu{};
    bool explicitFovCircle{};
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
        if (argument == "--aim-fov" && index + 1 < argc) {
            const auto parsed = Winshipping::Aim::parseFovDegrees(argv[++index]);
            if (!parsed.has_value()) {
                std::cerr << "--aim-fov must be an integer from 1 to 360\n";
                return std::nullopt;
            }
            arguments.aimFovDegrees = *parsed;
            continue;
        }
        if (argument == "--fov-circle") {
            arguments.aimFovCircle = true;
            explicitFovCircle = true;
            continue;
        }
        if (argument == "--no-fov-circle") {
            arguments.aimFovCircle = false;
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
        if (argument == "--headshot-range" && index + 1 < argc) {
            const auto parsed = parseHeadAimRange(argv[++index]);
            if (!parsed.has_value()) {
                std::cerr << "--headshot-range must be a finite distance from 0 to " << Config::MaximumHeadAimRangeMeters << " meters\n";
                return std::nullopt;
            }
            arguments.headAimRangeMeters = *parsed;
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
        if (argument == "--box-probe") { arguments.boxProbe = true; continue; }
        if (argument == "--keyboard-probe") { arguments.keyboardProbe = true; continue; }
        if (argument == "--bone-probe") {
            arguments.boneProbe = true;
            continue;
        }
        if (argument == "--llama-probe") {
            arguments.llamaProbe = true;
            continue;
        }
        if (argument == "--chest-probe") {
            arguments.chestProbe = true;
            continue;
        }
        if (argument == "--item-probe") {
            arguments.itemProbe = true;
            continue;
        }
        if (argument == "--world-object-probe") { arguments.worldObjectProbe = true; continue; }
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
        if (argument == "--ignore-downed") {
            arguments.ignoreDowned = true;
            continue;
        }
        if (argument == "--include-downed") {
            arguments.ignoreDowned = false;
            continue;
        }
        if (argument == "--print-actors") {
            arguments.printActors = true;
            continue;
        }
        if (argument == "--boxes") {
            arguments.boxes = true;
            explicitBoxes = true;
            continue;
        }
        if (argument == "--no-boxes") {
            arguments.boxes = false;
            continue;
        }
        if (argument == "--bones" || argument == "--skeletons") {
            arguments.skeletons = true;
            explicitBones = true;
            continue;
        }
        if (argument == "--no-bones" || argument == "--no-skeletons") {
            arguments.skeletons = false;
            explicitBones = false;
            continue;
        }
        if (argument == "--llamas") {
            arguments.llamaMarkers = true;
            explicitLlamas = true;
            continue;
        }
        if (argument == "--no-llamas") {
            arguments.llamaMarkers = false;
            explicitLlamas = false;
            continue;
        }
        if (argument == "--debug-chest-sites") {
            arguments.debugPossibleChestSites = true;
            explicitChestSites = true;
            continue;
        }
        if (argument == "--no-debug-chest-sites") {
            arguments.debugPossibleChestSites = false;
            explicitChestSites = false;
            continue;
        }
        if (argument == "--debug") {
            arguments.debug = true;
            continue;
        }
        if (argument == "--shotgun-head-aim") {
            arguments.shotgunHeadAim = true;
            continue;
        }
        if (argument == "--no-shotgun-head-aim") {
            arguments.shotgunHeadAim = false;
            continue;
        }
        if (argument == "--items") {
            arguments.itemOverlayEnabled = true;
            explicitItems = true;
            continue;
        }
        if (argument == "--no-items") {
            arguments.itemOverlayEnabled = false;
            continue;
        }
        if (argument == "--chests") {
            arguments.chestIndicators = true;
            explicitChests = true;
            continue;
        }
        if (argument == "--no-chests") {
            arguments.chestIndicators = false;
            continue;
        }
        if (argument == "--chest-distance" && index + 1 < argc) {
            const auto value = parseHeadAimRange(argv[++index]);
            if (!value) {
                std::cerr << "--chest-distance must be a finite distance from 0 to 1000 meters\n";
                return std::nullopt;
            }
            arguments.chestMaxDistanceMeters = *value;
            continue;
        }
        if (argument == "--vending-machines") { arguments.vendingMachines = true; explicitVending = true; continue; }
        if (argument == "--no-vending-machines") { arguments.vendingMachines = false; continue; }
        if (argument == "--closest-vehicle") { arguments.closestVehicle = true; explicitClosestVehicle = true; continue; }
        if (argument == "--no-closest-vehicle") { arguments.closestVehicle = false; continue; }
        if (argument == "--vending-rarity" && index + 1 < argc) {
            if (!Winshipping::Items::parseMinimumRarity(argv[++index], arguments.vendingMinimumRarity)) { std::cerr << "--vending-rarity must be all, common, uncommon, rare, epic, legendary, mythic, transcendent, or unattainable\n"; return std::nullopt; }
            continue;
        }
        if (argument == "--vending-distance" && index + 1 < argc) {
            const auto value = parseHeadAimRange(argv[++index]);
            if (!value) { std::cerr << "--vending-distance must be a finite distance from 0 to 1000 meters\n"; return std::nullopt; }
            arguments.vendingMaxDistanceMeters = *value;
            continue;
        }
        if (argument == "--item-ammo") {
            arguments.itemIncludeAmmo = true;
            continue;
        }
        if (argument == "--no-item-ammo") {
            arguments.itemIncludeAmmo = false;
            continue;
        }
        if (argument == "--item-rarity" && index + 1 < argc) {
            if (!Winshipping::Items::parseMinimumRarity(argv[++index], arguments.itemMinimumRarity)) { std::cerr << "--item-rarity must be all, common, uncommon, rare, epic, legendary, mythic, transcendent, or unattainable\n"; return std::nullopt; }
            continue;
        }
        if (argument == "--item-exclude-selected-rarity-weapons") { arguments.itemExcludeSelectedRarityWeapons = true; continue; }
        if (argument == "--no-item-exclude-selected-rarity-weapons") { arguments.itemExcludeSelectedRarityWeapons = false; continue; }
        if (argument == "--item-distance" && index + 1 < argc) {
            const auto value = parseHeadAimRange(argv[++index]);
            if (!value) { std::cerr << "--item-distance must be a finite distance from 0 to 1000 meters\n"; return std::nullopt; }
            arguments.itemMaxDistanceMeters = *value;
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
    if (arguments.readOnly && (explicitBoxes || explicitBones || explicitLlamas || explicitChestSites || explicitChests || explicitItems || explicitVending || explicitClosestVehicle || explicitMenu || explicitFovCircle)) {
        std::cerr << "--read-only cannot be combined with an explicitly requested display plane or menu\n";
        return std::nullopt;
    }
    if (arguments.readOnly) {
        arguments.boxes = false;
        arguments.skeletons = false;
        arguments.llamaMarkers = false;
        arguments.debugPossibleChestSites = false;
        arguments.chestIndicators = false;
        arguments.itemOverlayEnabled = false;
        arguments.vendingMachines = false;
        arguments.closestVehicle = false;
        arguments.shotgunHeadAim = false;
        arguments.menuEnabled = false;
        arguments.aimEnabled = false;
        arguments.aimFovCircle = false;
        arguments.debug = false;
    }
    return arguments;
}

const char* boneSourceName(Unreal::BoneArraySource source) {
    if (source == Unreal::BoneArraySource::Primary) return "mesh+0x660";
    return "mesh+0x670";
}

std::string renderFrame(const Unreal::ActorSnapshot& snapshot, const std::optional<Unreal::AimResult>& aim, const std::optional<Unreal::GroundItemSnapshot>& groundItems, std::uint64_t imageBase, const Arguments& arguments, const std::optional<std::uint64_t>& currentVehicle, const std::optional<Unreal::WeaponSnapshot>& currentWeapon, const std::optional<std::size_t>& boxCount, std::size_t skeletonCount, std::size_t llamaCount, std::size_t markerCount, double pawnSmoothing, bool aimKeyDown) {
    std::ostringstream frame;
    frame << Config::TargetProcessName << " | base=0x" << std::hex << imageBase << " world=0x" << snapshot.world << " game_state=0x" << snapshot.gameState << std::dec;
    frame << " | players=" << snapshot.reportedCount << " positioned=" << snapshot.positions.size() << " raw=" << snapshot.rawCount << " bots_filtered=" << snapshot.filteredBotCount << '\n';
    frame << "unresolved: pawn=" << snapshot.missingPawnCount << " root=" << snapshot.missingRootCount << " location=" << snapshot.invalidLocationCount << " read_faults=" << snapshot.readFaultCount << '\n';
    frame << "boxes=";
    if (!arguments.boxes) frame << "disabled";
    else if (!boxCount.has_value()) frame << "renderer unavailable";
    else frame << "active=" << *boxCount << " visible/occluded retained-plane";
    frame << '\n';
    frame << "skeletons=";
    if (!arguments.skeletons) frame << "disabled";
    else frame << "resolved=" << skeletonCount << " visible/occluded retained-plane";
    frame << '\n';
    frame << "llama-markers=";
    if (!arguments.llamaMarkers) frame << "disabled";
    else frame << "tracked=" << llamaCount << " onscreen=" << markerCount;
    frame << '\n';
    frame << "item-overlay=";
    if (!arguments.itemOverlayEnabled) frame << "disabled";
    else if (!groundItems.has_value()) frame << "context unavailable";
    else frame << "tracked=" << groundItems->positions.size() << " scanned=" << groundItems->scannedActors << " pending=" << groundItems->pendingActors << " class=" << (groundItems->pickupClassVerified ? "verified" : "fallback") << " weapon-class=" << (groundItems->weaponClassVerified ? "verified" : "unavailable") << " max-distance=" << arguments.itemMaxDistanceMeters << "m";
    frame << '\n';
    frame << "vehicle=";
    if (!arguments.vehicleSmoothing.has_value()) frame << "detection disabled";
    else if (!currentVehicle.has_value()) frame << "unavailable";
    else if (*currentVehicle == 0) frame << "off";
    else frame << "on actor=0x" << std::hex << *currentVehicle << std::dec;
    if (arguments.vehicleSmoothing.has_value()) frame << " vehicle-smoothing=" << std::fixed << std::setprecision(2) << *arguments.vehicleSmoothing;
    frame << '\n';
    frame << "weapon=";
    if (!hasWeaponSmoothing(arguments) && !arguments.shotgunHeadAim) frame << "detection disabled";
    else if (!currentWeapon.has_value()) frame << "unavailable";
    else {
        if (currentWeapon->actor == 0) frame << "unarmed";
        else frame << "actor=0x" << std::hex << currentWeapon->actor << " definition=0x" << currentWeapon->definition << std::dec;
        frame << " type=" << Unreal::weaponCategoryName(currentWeapon->category);
        if (!currentWeapon->name.empty()) frame << " name=\"" << currentWeapon->name << '"';
        const auto overrideSmoothing = configuredWeaponSmoothing(arguments, currentWeapon);
        if (overrideSmoothing.has_value()) frame << " weapon-smoothing=" << std::fixed << std::setprecision(2) << *overrideSmoothing;
    }
    if (arguments.shotgunHeadAim) frame << " shotgun-head=" << (Winshipping::Aim::shotgunHeadOverride(true, currentWeapon) ? "active" : "waiting");
    frame << '\n';
    frame << "aim=";
    if (arguments.readOnly) frame << "disabled (read-only)";
    else if (!aim.has_value()) frame << "context unavailable";
    else if (aim->target == 0) frame << (aim->activationDown ? "no enemy pawn" : "idle (no enemy pawn)");
    else {
        frame << (aim->activationDown ? (aim->inputApplied ? "active" : "input failed") : "idle") << " local=0x" << std::hex << aim->localPawn << " target=0x" << aim->target << std::dec;
        frame << " teams=" << static_cast<unsigned int>(aim->localTeam) << "->" << static_cast<unsigned int>(aim->targetTeam) << " bone=" << aim->targetBone;
        frame << " distance=" << std::fixed << std::setprecision(1) << aim->targetDistanceMeters << "m fov_delta=" << std::setprecision(2) << aim->angularDistance;
        frame << " camera=(" << aim->cameraPitch << ',' << aim->cameraYaw << ") desired=(" << aim->desiredPitch << ',' << aim->desiredYaw << ") output=(" << aim->outputPitch << ',' << aim->outputYaw << ')';
    }
    frame << " activation=" << Winshipping::Input::aimKeyName(arguments.aimKey) << ':' << (aimKeyDown ? "down" : "up") << " mode=" << (arguments.aimOutputMode == AimOutputMode::Memory ? "memory" : "mouse") << " smoothing=" << std::fixed << std::setprecision(2) << pawnSmoothing << " fov=" << arguments.aimFovDegrees << "deg circle=" << (arguments.aimFovCircle ? "on" : "off") << " head-range=" << arguments.headAimRangeMeters << "m\n";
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
    std::cerr << "menu settings path: " << (menuConfigPath.empty() ? "<unavailable>" : menuConfigPath.string()) << '\n';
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
    if (arguments->keyboardProbe) return Winshipping::Diagnostics::probeKeyboard(os, std::cout) ? 0 : 1;

    const bool oneShot = arguments->offsetProbe || arguments->boxProbe || arguments->boneProbe || arguments->llamaProbe || arguments->chestProbe || arguments->itemProbe || arguments->worldObjectProbe || arguments->clearAim;
    GuestProcess process;
    std::uint64_t imageBase = 0;
    std::uint32_t gamePid = 0;
    std::uint64_t gameAddress = 0;
    bool gameAttached = false;
    if (oneShot) {
        std::string reason;
        if (!os.refreshProcessList(reason)) {
            std::cerr << "could not enumerate Windows processes: " << reason << '\n';
            return 1;
        }
        auto found = Winshipping::findGame(os, physicalMemory, physicalRanges, reason);
        if (!found.has_value()) {
            std::cerr << "could not attach to " << Config::TargetProcessName << ": " << reason << '\n';
            return 1;
        }
        process = std::move(found->process);
        imageBase = found->imageBase;
        gamePid = found->pid;
        gameAddress = found->processAddress;
        gameAttached = true;
        std::cout << "attached to " << Config::TargetProcessName << " (PID " << gamePid << ", base 0x" << std::hex << imageBase << ", DTB 0x" << found->dtb << std::dec << ")\n";
    }
    if (arguments->offsetProbe) return OffsetProbe::run(process, imageBase, std::cout) ? 0 : 1;
    if (arguments->boxProbe) {
        const auto snapshot = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
        if (!snapshot) { std::cerr << "box probe: actor snapshot unavailable\n"; return 1; }
        const auto targets = Unreal::playerBoxTargets(process, *snapshot, {}, arguments->ignoreTeams);
        Unreal::BoxProjectionDebug debug;
        const auto boxes = Unreal::projectPlayerBoxes(process, *snapshot, targets, 1920, 1080, &debug);
        std::cout << "box probe: raw=" << snapshot->rawCount << " reported=" << snapshot->reportedCount << " positioned=" << snapshot->positions.size() << " missing_pawn=" << snapshot->missingPawnCount << " missing_root=" << snapshot->missingRootCount << " invalid_location=" << snapshot->invalidLocationCount << " read_faults=" << snapshot->readFaultCount << " local_pawn=0x" << std::hex << snapshot->localPawn << std::dec << " local_team=" << static_cast<unsigned>(snapshot->localTeam) << " targets=" << targets.size() << " projected=" << boxes.size() << " camera=" << (debug.cameraValid ? "valid" : "invalid") << " fov=" << debug.cameraFov << '\n';
        const auto weapon = Unreal::currentWeapon(process, *snapshot);
        const bool forceShotgunHead = Winshipping::Aim::shotgunHeadOverride(arguments->shotgunHeadAim, weapon);
        const auto aim = Unreal::aimAtNearestPawn(process, *snapshot, arguments->smoothing, arguments->headAimRangeMeters, arguments->aimFovDegrees, true, arguments->ignoreTeams, false, forceShotgunHead, arguments->ignoreDowned);
        std::cout << "aim probe: target=0x" << std::hex << (aim ? aim->target : 0) << std::dec << " bone=" << (aim ? aim->targetBone : -1) << " angle=" << (aim ? aim->angularDistance : 0.0) << " activation=simulated-read-only\n";
        std::cout << "weapon probe: actor=0x" << std::hex << (weapon ? weapon->actor : 0) << " definition=0x" << (weapon ? weapon->definition : 0) << std::dec << " category=" << (weapon ? Unreal::weaponCategoryName(weapon->category) : "unavailable") << " shotgun-head=" << (Winshipping::Aim::shotgunHeadOverride(arguments->shotgunHeadAim, weapon) ? "active" : "waiting") << " name=\"" << (weapon ? weapon->name : "") << "\"\n";
        for (std::size_t index = 0; index < std::min<std::size_t>(debug.players.size(), 12); ++index) std::cout << "  target[" << index << "] actor=0x" << std::hex << debug.players[index].actor << std::dec << " anchor=(" << debug.players[index].rootX << ',' << debug.players[index].rootY << ',' << debug.players[index].rootZ << ") visible=" << debug.players[index].visible << " reason=" << Unreal::boxProjectionFailureName(debug.players[index].failure) << '\n';
        return 0;
    }
    if (arguments->worldObjectProbe) {
        const auto snapshot = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
        if (!snapshot) { std::cerr << "could not resolve a live actor snapshot for world-object probe\n"; return 1; }
        const auto objects = Winshipping::World::scan(process, imageBase, snapshot->world, &std::cout);
        const auto markers = Unreal::projectWorldObjectMarkers(process, *snapshot, objects, true, arguments->vendingMinimumRarity, arguments->vendingMaxDistanceMeters, true, arguments->vehicleTypesEnabled, 1920, 1080);
        std::cout << "world-object overlay probe: tracked=" << objects.size() << " onscreen=" << markers.size() << " at 1920x1080\n";
        return 0;
    }
    if (arguments->chestProbe) {
        for (int attempt = 0; attempt < 100; ++attempt) {
            const auto snapshot = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
            if (snapshot) {
                const auto scanStart = std::chrono::steady_clock::now();
                const auto result = Winshipping::Chests::scan(process, imageBase, snapshot->world, &std::cout);
                const auto scanTime = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - scanStart);
                std::cout << "chest probe: scan_us=" << scanTime.count() << '\n';
                Vancar::Ui::UiDrawList siteFrame;
                const auto markers = Winshipping::Chests::drawPossibleSites(siteFrame, process, *snapshot, result.possibleSites, 1920, 1080);
                std::cout << "possible site overlay probe: tracked=" << result.possibleSites.size() << " onscreen=" << markers << " commands=" << siteFrame.commands().size() << " at 1920x1080\n";
                const auto lootMarkers = Winshipping::Chests::projectLootChests(process, *snapshot, result.lootChests, arguments->chestMaxDistanceMeters, arguments->chestRareOnly, 1920, 1080);
                Vancar::Ui::UiDrawList lootFrame;
                Winshipping::Chests::drawLootChests(lootFrame, lootMarkers);
                std::cout << "loot chest overlay probe: tracked=" << result.lootChests.size() << " onscreen=" << lootMarkers.size() << " commands=" << lootFrame.commands().size() << " max_distance_m=" << arguments->chestMaxDistanceMeters << " at 1920x1080\n";
                return result.classVerified ? 0 : 1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::cerr << "could not resolve a live actor snapshot for chest probe\n";
        return 1;
    }
    if (arguments->itemProbe) {
        for (int sample = 0; sample < 5; ++sample) {
            const auto snapshot = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
            if (!snapshot) {
                std::cout << "item probe: sample=" << sample << " actor_snapshot=unavailable\n";
            } else {
                const auto items = Unreal::findGroundItems(process, imageBase, *snapshot);
                const auto markers = Unreal::projectItemMarkers(process, *snapshot, items, arguments->itemMaxDistanceMeters, arguments->itemIncludeAmmo, arguments->itemMinimumRarity, arguments->itemExcludeSelectedRarityWeapons, 1920, 1080, arguments->itemBlacklist, arguments->itemKeywords, arguments->itemKeywordTracers);
                const std::size_t weapons = static_cast<std::size_t>(std::count_if(items.positions.begin(), items.positions.end(), [](const Unreal::GroundItemPosition& item) { return item.isWeapon; }));
                std::cout << "item probe: sample=" << sample << " scanned=" << items.scannedActors << " pending=" << items.pendingActors << " class=" << (items.pickupClassVerified ? "verified" : "fallback") << " weapon-class=" << (items.weaponClassVerified ? "verified" : "unavailable") << " tracked=" << items.positions.size() << " weapons=" << weapons << " onscreen=" << markers.size() << '\n';
            }
            std::cout << std::flush;
            if (sample != 4) std::this_thread::sleep_for(Config::GroundItemRefreshInterval + std::chrono::milliseconds(100));
        }
        return 0;
    }
    if (arguments->llamaProbe) {
        for (int attempt = 0; attempt < 100; ++attempt) {
            const auto snapshot = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
            if (snapshot.has_value()) {
                Unreal::probeLlamas(process, *snapshot, std::cout);
                const auto llamas = Unreal::llamaPositions(process, *snapshot);
                const auto markers = Unreal::projectLlamaMarkers(process, *snapshot, llamas, 1920, 1080);
                std::cout << "llama overlay probe: tracked=" << llamas.size() << " onscreen=" << markers.size() << " at 1920x1080\n";
                return 0;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::cerr << "could not resolve a live actor snapshot for llama probe\n";
        return 1;
    }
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
            const auto targets = Unreal::playerBoxTargets(process, *snapshot, {}, arguments->ignoreTeams);
            const auto skeletons = Unreal::playerSkeletons(process, targets);
            const auto lines = Unreal::projectPlayerSkeletons(process, *snapshot, skeletons, 1920, 1080);
            std::cout << "skeleton overlay probe: eligible=" << targets.size() << " resolved=" << skeletons.size() << " projected_links=" << lines.size() << " at 1920x1080\n";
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
    Winshipping::Platform::Pc::InputBackend inputBackend;
    if (!inputBackend.initialize(os, arguments->menuEnabled)) {
        std::cerr << "could not resolve the Windows guest keyboard/mouse-button state\n";
        return 1;
    }
    Winshipping::Ui::ControlMenu menu;
    const auto persistMenu = [&]() {
        std::string error;
        if (!saveMenuSettingsAtomic(menuConfigPath, persistentSettings, error)) std::cerr << "could not save menu settings: " << error << '\n';
    };
    BoxOverlay boxOverlay;
    std::optional<std::size_t> boxCount;
    if (arguments->boxes || arguments->skeletons || arguments->llamaMarkers || arguments->debugPossibleChestSites || arguments->chestIndicators || arguments->itemOverlayEnabled || arguments->vendingMachines || arguments->closestVehicle || (arguments->aimEnabled && arguments->aimFovCircle) || arguments->menuEnabled) {
        if (!boxOverlay.startForWindowsKernel(std::string(Config::QemuTarget), os, arguments->displayHead, arguments->noPause)) {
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
    std::uint16_t scheduledOverlayRefreshRateHz = arguments->overlayRefreshRateHz;
    auto nextLlamaRefresh = start;
    auto nextSiteRefresh = start;
    auto nextChestDiscovery = start;
    auto nextChestStateRefresh = start;
    auto nextWorldObjectRefresh = start;
    auto nextVehicleOccupancyRefresh = start;
    auto nextBoxDebug = start + std::chrono::seconds(1);
    auto nextProcessScan = start;
    auto nextVehicleStateRefresh = start;
    auto nextWeaponStateRefresh = start;
    auto lastActorRefresh = start;
    auto lastHealthyActorRefresh = start;
    auto nextCircleCameraRefresh = start;
    std::uint64_t lastWorld = 0;
    enum class SpecialAimMode { None, Pawn };
    SpecialAimMode specialAimMode = SpecialAimMode::None;
    AimOutputMode activeAimOutputMode = arguments->aimOutputMode;
    bool memoryAimTouched{};
    std::optional<Unreal::ActorSnapshot> snapshot;
    std::optional<Unreal::AimResult> aim;
    std::optional<double> circleCameraFov;
    std::optional<Unreal::GroundItemSnapshot> groundItems;
    Winshipping::Ui::ItemIconCatalog itemIcons;
    std::optional<std::uint64_t> currentVehicle;
    std::optional<Unreal::WeaponSnapshot> currentWeapon;
    std::vector<Unreal::PlayerBoxTarget> boxTargets;
    std::vector<Unreal::PlayerSkeleton> skeletons;
    std::vector<Unreal::LlamaPosition> llamas;
    std::vector<Winshipping::Chests::PossibleSite> possibleChestSites;
    std::vector<Winshipping::Chests::LootChest> lootChests;
    std::vector<Unreal::WorldObjectPosition> worldObjects;
    std::size_t projectedLlamaCount{};
    std::size_t projectedItemCount{};
    std::size_t projectedChestCount{};
    std::vector<Unreal::ItemMarker> projectedItemMarkers;
    bool previousBlacklistKeyDown{};
    std::size_t itemDrawCommands{};
    Vancar::Ui::UiDrawList overlayUi;
    Unreal::BoxProjectionDebug boxProjectionDebug;
    BoxDebugCounters boxDebugCounters;
    std::string lastProcessStatus;
    const auto detachGame = [&]() {
        gameAttached = false;
        gamePid = 0;
        gameAddress = 0;
        imageBase = 0;
        process = GuestProcess{};
        snapshot.reset();
        aim.reset();
        circleCameraFov.reset();
        nextCircleCameraRefresh = std::chrono::steady_clock::now();
        groundItems.reset();
        currentVehicle.reset();
        currentWeapon.reset();
        boxTargets.clear();
        skeletons.clear();
        llamas.clear();
        possibleChestSites.clear();
        lootChests.clear();
        worldObjects.clear();
        nextVehicleOccupancyRefresh = std::chrono::steady_clock::now();
        nextSiteRefresh = std::chrono::steady_clock::now();
        nextChestDiscovery = std::chrono::steady_clock::now();
        nextChestStateRefresh = std::chrono::steady_clock::now();
        projectedLlamaCount = 0;
        projectedItemCount = 0;
        projectedChestCount = 0;
        projectedItemMarkers.clear();
        itemDrawCommands = 0;
        boxCount.reset();
        lastWorld = 0;
        specialAimMode = SpecialAimMode::None;
        memoryAimTouched = false;
        inputBackend.resetAimMovement();
        Unreal::resetSessionCaches();
    };
    while (!stopRequested) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= nextProcessScan) {
            std::string status;
            if (os.refreshProcessList(status)) {
                if (gameAttached) {
                    WindowsProcessInfo current{};
                    if (os.process_info_by_pid(gamePid, &current) != 0 || current.address != gameAddress || !windowsProcessNameMatches(current.name, Config::TargetProcessName)) {
                        std::cerr << "game process exited; overlay remains available\n";
                        detachGame();
                    } else if (now - lastHealthyActorRefresh >= std::chrono::seconds(3)) {
                        std::cerr << "game actor reads stale; refreshing process memory attachment\n";
                        detachGame();
                    }
                }
                if (!gameAttached) {
                    auto found = Winshipping::findGame(os, physicalMemory, physicalRanges, status);
                    if (found.has_value()) {
                        Unreal::resetSessionCaches();
                        process = std::move(found->process);
                        imageBase = found->imageBase;
                        gamePid = found->pid;
                        gameAddress = found->processAddress;
                        gameAttached = true;
                        nextActorRefresh = now;
                        nextBoxAnchorRefresh = now;
                        nextLlamaRefresh = now;
                        nextSiteRefresh = now;
                        nextChestDiscovery = now;
                        nextChestStateRefresh = now;
                        nextWorldObjectRefresh = now;
                        nextVehicleOccupancyRefresh = now;
                        nextVehicleStateRefresh = now;
                        nextWeaponStateRefresh = now;
                        lastActorRefresh = now;
                        lastHealthyActorRefresh = now;
                        std::cerr << "attached to " << Config::TargetProcessName << " (PID " << gamePid << ", base 0x" << std::hex << imageBase << ", DTB 0x" << found->dtb << std::dec << ")\n";
                    }
                } else status.clear();
            } else status = "Windows process enumeration unavailable: " + status;
            if (!status.empty() && status != lastProcessStatus) std::cerr << "waiting for " << Config::TargetProcessName << ": " << status << '\n';
            lastProcessStatus = status;
            nextProcessScan = now + std::chrono::seconds(2);
        }
        inputBackend.poll(os, now);
        if (arguments->menuEnabled) {
            menu.setGameAttached(gameAttached);
            if (menu.update(inputBackend.state(), boxOverlay.viewport().value_or(OverlayViewport{1920, 1080}), now, *arguments, persistentSettings, persistMenu)) nextBoxRefresh = now;
        }
        if (scheduledOverlayRefreshRateHz != arguments->overlayRefreshRateHz) { scheduledOverlayRefreshRateHz = arguments->overlayRefreshRateHz; nextBoxRefresh = now; }
        const bool blacklistKeyDown = inputBackend.isDown(0x4F);
        if (blacklistKeyDown && !previousBlacklistKeyDown && !menu.visible() && arguments->itemOverlayEnabled && !arguments->readOnly) {
            const auto viewport = boxOverlay.viewport();
            if (viewport.has_value()) {
                const auto selected = Winshipping::Items::itemAtCrosshair(projectedItemMarkers, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height));
                if (selected && Winshipping::Items::addBlacklistItem(arguments->itemBlacklist, *selected)) {
                    Winshipping::Items::addBlacklistItem(persistentSettings.itemBlacklist, *selected);
                    persistMenu();
                    projectedItemMarkers.erase(std::remove_if(projectedItemMarkers.begin(), projectedItemMarkers.end(), [&](const Unreal::ItemMarker& marker) { return Winshipping::Items::blacklisted(arguments->itemBlacklist, marker.name); }), projectedItemMarkers.end());
                    std::cerr << "blacklisted loot item: " << *selected << '\n';
                }
            }
        }
        previousBlacklistKeyDown = blacklistKeyDown;
        if (activeAimOutputMode != arguments->aimOutputMode) {
            if (specialAimMode == SpecialAimMode::Pawn && snapshot) Unreal::aimAtNearestPawn(process, *snapshot, arguments->smoothing, arguments->headAimRangeMeters, arguments->aimFovDegrees, false, arguments->ignoreTeams, true, false, arguments->ignoreDowned);
            specialAimMode = SpecialAimMode::None;
            inputBackend.resetAimMovement();
            activeAimOutputMode = arguments->aimOutputMode;
        }
        if (arguments->aimOutputMode == AimOutputMode::Mouse) inputBackend.ensureMouse(std::string(Config::QemuTarget), arguments->mouseEvdev, now);
        const bool featureInputSuppressed = menu.visible();
        const bool aimKeyDown = !featureInputSuppressed && inputBackend.isDown(arguments->aimKey);
        double pawnSmoothing = effectivePawnSmoothing(*arguments, currentVehicle, currentWeapon);
        bool actorRefreshed = false;
        if (gameAttached && now >= nextActorRefresh) {
            if (arguments->debug) ++boxDebugCounters.actorRefreshes;
            const auto refreshed = Unreal::actorPositions(process, imageBase, arguments->ignoreIsABot);
            if (refreshed.has_value()) {
                if (snapshot.has_value() && lastWorld != 0 && refreshed->world != lastWorld) {
                    if (specialAimMode == SpecialAimMode::Pawn) Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, arguments->headAimRangeMeters, arguments->aimFovDegrees, false, arguments->ignoreTeams, true, false, arguments->ignoreDowned);
                    groundItems.reset();
                    projectedItemMarkers.clear();
                    skeletons.clear();
                    llamas.clear();
                    possibleChestSites.clear();
                    lootChests.clear();
                    worldObjects.clear();
                    nextLlamaRefresh = now;
                    nextSiteRefresh = now;
                    nextChestDiscovery = now;
                    nextChestStateRefresh = now;
                    nextWorldObjectRefresh = now;
                    nextVehicleOccupancyRefresh = now;
                    currentVehicle.reset();
                    currentWeapon.reset();
                    nextVehicleStateRefresh = now;
                    nextWeaponStateRefresh = now;
                    specialAimMode = SpecialAimMode::None;
                    inputBackend.resetAimMovement();
                }
                snapshot = std::move(*refreshed);
                lastWorld = snapshot->world;
                lastActorRefresh = now;
                if (!snapshot->positions.empty() || (snapshot->missingRootCount == 0 && snapshot->invalidLocationCount == 0 && snapshot->readFaultCount == 0)) lastHealthyActorRefresh = now;
                actorRefreshed = true;
            } else {
                if (arguments->debug) ++boxDebugCounters.actorRefreshFailures;
                if (snapshot.has_value() && now - lastActorRefresh >= Config::ActorSnapshotExpiry) {
                    if (specialAimMode == SpecialAimMode::Pawn) Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, arguments->headAimRangeMeters, arguments->aimFovDegrees, false, arguments->ignoreTeams, true, false, arguments->ignoreDowned);
                    snapshot.reset();
                    projectedItemMarkers.clear();
                    skeletons.clear();
                    llamas.clear();
                    possibleChestSites.clear();
                    lootChests.clear();
                    worldObjects.clear();
                    nextSiteRefresh = now;
                    nextChestDiscovery = now;
                    nextChestStateRefresh = now;
                    nextWorldObjectRefresh = now;
                    nextVehicleOccupancyRefresh = now;
                    aim.reset();
                    currentVehicle.reset();
                    currentWeapon.reset();
                    nextVehicleStateRefresh = now;
                    nextWeaponStateRefresh = now;
                    specialAimMode = SpecialAimMode::None;
                    inputBackend.resetAimMovement();
                }
            }
            nextActorRefresh = now + Config::ActorRefreshInterval;
        }

        if ((arguments->boxes || arguments->skeletons) && actorRefreshed && snapshot.has_value()) {
            boxTargets = Unreal::playerBoxTargets(
                process, *snapshot, boxTargets, arguments->ignoreTeams);
            if (arguments->debug) ++boxDebugCounters.targetRebuilds;
            nextBoxAnchorRefresh = now + Config::BoxAnchorRefreshInterval;
        } else if ((arguments->boxes || arguments->skeletons) && snapshot.has_value() &&
                   now >= nextBoxAnchorRefresh) {
            const bool refreshed = Unreal::refreshPlayerBoxTargets(
                process, boxTargets, snapshot->worldSeconds);
            if (arguments->debug) {
                ++boxDebugCounters.anchorRefreshes;
                if (!refreshed) ++boxDebugCounters.anchorRefreshFailures;
            }
            nextBoxAnchorRefresh = now + Config::BoxAnchorRefreshInterval;
        }
        if (arguments->skeletons && actorRefreshed && snapshot.has_value()) skeletons = Unreal::playerSkeletons(process, boxTargets);
        else if (!arguments->skeletons) skeletons.clear();
        if (arguments->llamaMarkers && snapshot.has_value() && now >= nextLlamaRefresh) {
            llamas = Unreal::llamaPositions(process, *snapshot);
            nextLlamaRefresh = now + Config::LlamaMarkerRefreshInterval;
        } else if (!arguments->llamaMarkers) {
            llamas.clear();
            projectedLlamaCount = 0;
        }
        if (arguments->debugPossibleChestSites && snapshot.has_value() && now >= nextSiteRefresh) {
            possibleChestSites = Winshipping::Chests::scan(process, imageBase, snapshot->world, nullptr, Winshipping::Chests::ScanScope::PossibleSites).possibleSites;
            nextSiteRefresh = now + Config::PossibleChestSiteRefreshInterval;
        } else if (!arguments->debugPossibleChestSites) {
            possibleChestSites.clear();
            nextSiteRefresh = now;
        }
        if (arguments->chestIndicators && snapshot.has_value() && now >= nextChestDiscovery) {
            const auto result = Winshipping::Chests::scan(process, imageBase, snapshot->world, nullptr, Winshipping::Chests::ScanScope::LootChests);
            if (result.classVerified) lootChests = result.lootChests;
            else lootChests.clear();
            nextChestDiscovery = now + Config::LootChestDiscoveryRefreshInterval;
            nextChestStateRefresh = now + Config::LootChestStateRefreshInterval;
        } else if (!arguments->chestIndicators) {
            lootChests.clear();
            nextChestDiscovery = now;
        } else if (snapshot.has_value() && now >= nextChestStateRefresh) {
            Winshipping::Chests::refreshLootChests(process, lootChests);
            nextChestStateRefresh = now + Config::LootChestStateRefreshInterval;
        }
        if ((arguments->vendingMachines || arguments->closestVehicle) && snapshot.has_value() && now >= nextWorldObjectRefresh) {
            worldObjects = Winshipping::World::scan(process, imageBase, snapshot->world);
            nextWorldObjectRefresh = now + std::chrono::seconds(2);
            nextVehicleOccupancyRefresh = now + std::chrono::milliseconds(100);
        } else if (!arguments->vendingMachines && !arguments->closestVehicle) {
            worldObjects.clear();
            nextWorldObjectRefresh = now;
        } else if (arguments->closestVehicle && snapshot.has_value() && now >= nextVehicleOccupancyRefresh) {
            Winshipping::World::refreshVehicleOccupancy(process, worldObjects);
            nextVehicleOccupancyRefresh = now + std::chrono::milliseconds(100);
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
                overlayUi.clear();
                if (arguments->aimEnabled && arguments->aimFovCircle && snapshot.has_value()) {
                    if (now >= nextCircleCameraRefresh) {
                        circleCameraFov = Unreal::cameraHorizontalFov(process, *snapshot);
                        nextCircleCameraRefresh = now + std::chrono::milliseconds(50);
                    }
                    if (circleCameraFov.has_value()) {
                        const auto radius = Winshipping::Aim::projectedFovCircleRadius(arguments->aimFovDegrees, *circleCameraFov, viewport->width, viewport->height);
                        if (radius.has_value()) overlayUi.addCircle(static_cast<int>(viewport->width / 2), static_cast<int>(viewport->height / 2), static_cast<unsigned>(*radius), 2, (rgbToA2R10G10B10({91, 214, 221}) & 0x3FFFFFFFU) | 0x80000000U);
                    }
                }
                if (arguments->skeletons && snapshot.has_value()) {
                    const auto lines = Unreal::projectPlayerSkeletons(process, *snapshot, skeletons, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height));
                    for (const Unreal::SkeletonLine& line : lines) overlayUi.addLine(line.x1, line.y1, line.x2, line.y2, 2, rgbToA2R10G10B10(Winshipping::Overlay::playerColor(line.downed, line.visible, arguments->visibleColor, arguments->occludedColor, arguments->downedColor)));
                }
                projectedLlamaCount = 0;
                if (arguments->llamaMarkers && snapshot.has_value()) {
                    const auto markers = Unreal::projectLlamaMarkers(process, *snapshot, llamas, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height));
                    projectedLlamaCount = markers.size();
                    for (const Unreal::LlamaMarker& marker : markers) overlayUi.addLlamaMarker(marker.x, marker.y);
                }
                if (arguments->debugPossibleChestSites && snapshot.has_value()) Winshipping::Chests::drawPossibleSites(overlayUi, process, *snapshot, possibleChestSites, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height));
                projectedChestCount = 0;
                if (arguments->chestIndicators && snapshot.has_value()) {
                    const auto markers = Winshipping::Chests::projectLootChests(process, *snapshot, lootChests, arguments->chestMaxDistanceMeters, arguments->chestRareOnly, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height));
                    projectedChestCount = markers.size();
                    Winshipping::Chests::drawLootChests(overlayUi, markers);
                }
                projectedItemCount = 0;
                projectedItemMarkers.clear();
                itemDrawCommands = 0;
                if (arguments->itemOverlayEnabled && snapshot.has_value() && groundItems.has_value()) {
                    projectedItemMarkers = Unreal::projectItemMarkers(process, *snapshot, *groundItems, arguments->itemMaxDistanceMeters, arguments->itemIncludeAmmo, arguments->itemMinimumRarity, arguments->itemExcludeSelectedRarityWeapons, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height), arguments->itemBlacklist, arguments->itemKeywords, arguments->itemKeywordTracers);
                    projectedItemCount = projectedItemMarkers.size();
                    const std::size_t commandsBeforeItems = overlayUi.commands().size();
                    Winshipping::Ui::drawItemMarkers(overlayUi, itemIcons, projectedItemMarkers, viewport->width, viewport->height, arguments->itemKeywordTracers);
                    itemDrawCommands = overlayUi.commands().size() - commandsBeforeItems;
                }
                if ((arguments->vendingMachines || arguments->closestVehicle) && snapshot.has_value()) {
                    const auto markers = Unreal::projectWorldObjectMarkers(process, *snapshot, worldObjects, arguments->vendingMachines, arguments->vendingMinimumRarity, arguments->vendingMaxDistanceMeters, arguments->closestVehicle, arguments->vehicleTypesEnabled, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height));
                    Winshipping::Ui::drawWorldObjectMarkers(overlayUi, markers, viewport->width, viewport->height);
                }
                if (!boxOverlay.submit(boxes, overlayUi.empty() ? nullptr : &overlayUi, arguments->visibleColor, arguments->occludedColor, arguments->downedColor, arguments->menuEnabled && menu.visible() ? &menu.frame() : nullptr)) {
                    std::cerr << "\nretained display plane stopped unexpectedly\n";
                    stopRequested = 1;
                } else boxCount = boxes.size();
            }
            const auto configuredRefreshInterval = Winshipping::App::overlayRefreshInterval(arguments->overlayRefreshRateHz);
            nextBoxRefresh = now + (snapshot.has_value() ? configuredRefreshInterval : std::chrono::microseconds{16000});
        }

        if (snapshot.has_value()) {
            if (arguments->vehicleSmoothing.has_value() && now >= nextVehicleStateRefresh) {
                currentVehicle = Unreal::currentVehicle(process, *snapshot);
                nextVehicleStateRefresh = now + Config::VehicleStateRefreshInterval;
            }
            if ((hasWeaponSmoothing(*arguments) || arguments->shotgunHeadAim) && now >= nextWeaponStateRefresh) {
                currentWeapon = Unreal::currentWeapon(process, *snapshot);
                nextWeaponStateRefresh = now + Config::WeaponStateRefreshInterval;
            }
            pawnSmoothing = effectivePawnSmoothing(*arguments, currentVehicle, currentWeapon);
            const bool forceShotgunHead = Winshipping::Aim::shotgunHeadOverride(arguments->shotgunHeadAim, currentWeapon);
            if (actorRefreshed && arguments->itemOverlayEnabled) groundItems = Unreal::findGroundItems(process, imageBase, *snapshot);
            else if (!arguments->itemOverlayEnabled) groundItems.reset();

            SpecialAimMode requestedMode = SpecialAimMode::None;
            if (!arguments->readOnly && arguments->aimEnabled && aimKeyDown) requestedMode = SpecialAimMode::Pawn;

            if (requestedMode != specialAimMode) {
                if (specialAimMode == SpecialAimMode::Pawn) aim = Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, arguments->headAimRangeMeters, arguments->aimFovDegrees, false, arguments->ignoreTeams, true, false, arguments->ignoreDowned);
                specialAimMode = requestedMode;
                inputBackend.resetAimMovement();
            }

            const bool writeMemory = arguments->aimOutputMode == AimOutputMode::Memory;
            if (specialAimMode == SpecialAimMode::Pawn) aim = Unreal::aimAtNearestPawn(process, *snapshot, pawnSmoothing, arguments->headAimRangeMeters, arguments->aimFovDegrees, true, arguments->ignoreTeams, writeMemory, forceShotgunHead, arguments->ignoreDowned);
            else if (!aim.has_value() || aim->activationDown) {
                aim = Unreal::AimResult{false, true, snapshot->localPawn, 0, snapshot->localTeam, 0xFF, -1, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
            }
            if (specialAimMode != SpecialAimMode::None && writeMemory) memoryAimTouched = true;
            if (specialAimMode != SpecialAimMode::None && !writeMemory && aim && aim->target && aim->activationDown) {
                if (!inputBackend.mouseReady()) {
                    aim->inputApplied = false;
                    inputBackend.resetAimMovement();
                } else {
                    aim->inputApplied = inputBackend.sendAimMovement(aim->outputPitch, aim->outputYaw, arguments->mouseDegreesPerCount);
                }
            } else if (!writeMemory) inputBackend.resetAimMovement();
        }

        if (arguments->debug && snapshot.has_value() && now >= nextBoxDebug) {
            printBoxDebug(*snapshot, boxProjectionDebug, boxDebugCounters,
                          boxOverlay);
            if (arguments->itemOverlayEnabled) std::cerr << "[item-debug] tracked=" << (groundItems ? groundItems->positions.size() : 0) << " projected=" << projectedItemCount << " draw_commands=" << itemDrawCommands << '\n';
            if (arguments->chestIndicators) std::cerr << "[chest-debug] tracked=" << lootChests.size() << " projected=" << projectedChestCount << " max_distance_m=" << arguments->chestMaxDistanceMeters << '\n';
            nextBoxDebug = now + std::chrono::seconds(1);
        }

        if (!arguments->debug && now >= nextDisplay && snapshot.has_value()) {
            std::cout << "\r\x1B[H" << renderFrame(*snapshot, aim, groundItems, imageBase, *arguments, currentVehicle, currentWeapon, boxCount, skeletons.size(), llamas.size(), projectedLlamaCount, pawnSmoothing, aimKeyDown) << "\x1B[J" << std::flush;
            nextDisplay = now + Config::DisplayInterval;
        } else if (!arguments->debug && now >= nextDisplay) {
            std::cout << "\r\x1B[H" << Config::TargetProcessName << (gameAttached ? " | actor snapshot unavailable\n" : " | waiting for game process; overlay and menu are ready\n") << "\x1B[J" << std::flush;
            nextDisplay = now + Config::DisplayInterval;
        }
        auto loopInterval = std::chrono::duration_cast<std::chrono::microseconds>(
            specialAimMode == SpecialAimMode::None ? Config::IdleLoopInterval : Config::ActiveLoopInterval);
        if (boxOverlay.running() && snapshot.has_value()) loopInterval = std::min(loopInterval, Winshipping::App::overlayRefreshInterval(arguments->overlayRefreshRateHz));
        std::this_thread::sleep_for(loopInterval);
    }
    if (gameAttached && !arguments->readOnly && memoryAimTouched && lastWorld != 0) Unreal::clearAimOffsets(process, lastWorld);
    boxOverlay.stop();
    std::cout << '\n';
    return 0;
}
