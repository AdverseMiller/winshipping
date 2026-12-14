#include "platform/linux/LinuxRuntime.hpp"

#include "Config.hpp"
#include "Unreal.hpp"
#include "aim/AimBonePolicy.hpp"
#include "aim/AimFov.hpp"
#include "app/MenuSettings.hpp"
#include "app/RefreshRate.hpp"
#include "chests/BuriedChestScanner.hpp"
#include "chests/LootChestOverlay.hpp"
#include "chests/PossibleSiteOverlay.hpp"
#include "items/ItemBlacklist.hpp"
#include "items/InventoryFilter.hpp"
#include "overlay/Color.hpp"
#include "overlay/PlayerColor.hpp"
#include "platform/linux/AgentClient.hpp"
#include "platform/linux/VehicleFlight.hpp"
#include "platform/linux/X11Input.hpp"
#include "platform/linux/X11Overlay.hpp"
#include "platform/linux/call/CallBridge.hpp"
#include "platform/linux/memory/LinuxDirectMemory.hpp"
#include "platform/linux/memory/LinuxProcessMemory.hpp"
#include "platform/linux/items/InventorySnapshot.hpp"
#include "ui/ControlMenu.hpp"
#include "ui/ItemIconCatalog.hpp"
#include "ui/ItemOverlay.hpp"
#include "ui/WorldObjectOverlay.hpp"
#include "world/WorldObjectScanner.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

namespace Winshipping::Linux {
namespace {

using Clock = std::chrono::steady_clock;
using Memory = Platform::Linux::LinuxDirectMemory;
using Input = Platform::Linux::X11Input;
constexpr std::chrono::seconds SnapshotFailureGrace{2};
constexpr std::chrono::seconds ChestDiscoveryRefreshInterval{1};

volatile std::sig_atomic_t stopRequested{};

void stopSignal(int) { stopRequested = 1; }

bool validPeImage(ProcessMemory& memory, std::uint64_t base) {
    std::array<std::uint8_t, 0x1000> header{};
    if (memory.read(base, MutableBytes(header)) != 0 || header[0] != 'M' || header[1] != 'Z') return false;
    std::uint32_t peOffset{};
    std::memcpy(&peOffset, header.data() + 0x3C, sizeof(peOffset));
    return peOffset <= 0x800 && peOffset + 4 <= header.size() && std::memcmp(header.data() + peOffset, "PE\0\0", 4) == 0;
}

struct Session {
    struct ChestScan {
        pid_t pid{};
        std::uint64_t world{};
        bool attached{};
        Chests::ScanResult result;
    };
    struct ItemScan {
        pid_t pid{};
        std::uint64_t world{};
        bool attached{};
        Unreal::GroundItemSnapshot result;
    };
    struct WorldObjectScan {
        pid_t pid{};
        std::uint64_t world{};
        bool attached{};
        std::vector<Unreal::WorldObjectPosition> result;
    };

    std::unique_ptr<Memory> memory;
    std::future<ChestScan> chestScan;
    std::future<ItemScan> itemScan;
    std::future<WorldObjectScan> worldObjectScan;
    pid_t pid{};
    std::uint64_t processStartTime{};
    std::uint64_t imageBase{};
    std::uint64_t world{};
    std::optional<Unreal::ActorSnapshot> snapshot;
    std::optional<Unreal::GroundItemSnapshot> groundItems;
    std::optional<Unreal::WeaponSnapshot> weapon;
    std::optional<std::uint64_t> vehicle;
    std::optional<double> cameraFov;
    std::vector<Unreal::PlayerBoxTarget> boxTargets;
    std::vector<Unreal::PlayerSkeleton> skeletons;
    std::vector<Unreal::LlamaPosition> llamas;
    std::vector<Chests::PossibleSite> sites;
    std::vector<Chests::LootChest> chests;
    std::vector<Unreal::WorldObjectPosition> worldObjects;
    std::vector<Unreal::ItemMarker> itemMarkers;
    Winshipping::Items::InventoryFilter inventoryFilter;
    bool inventoryAvailable{};
    Ui::ItemIconCatalog itemIcons;
    Clock::time_point nextProcessScan{};
    Clock::time_point nextActor{};
    Clock::time_point nextAnchor{};
    Clock::time_point nextItems{};
    Clock::time_point nextInventory{};
    Clock::time_point nextLlamas{};
    Clock::time_point nextSites{};
    Clock::time_point nextChests{};
    Clock::time_point nextChestState{};
    Clock::time_point nextWorldObjects{};
    Clock::time_point nextVehicleOccupancy{};
    Clock::time_point nextLocalState{};
    Clock::time_point nextCameraFov{};
    Clock::time_point lastActor{};
    std::string lastStatus;
    AgentState agentState{AgentState::Unavailable};
    Clock::time_point nextAgentQuery{};

    void resetWorld(Clock::time_point now, bool keepLastActor = false) {
        snapshot.reset();
        groundItems.reset();
        inventoryFilter.clear();
        inventoryAvailable = false;
        weapon.reset();
        vehicle.reset();
        cameraFov.reset();
        boxTargets.clear();
        skeletons.clear();
        llamas.clear();
        sites.clear();
        chests.clear();
        worldObjects.clear();
        itemMarkers.clear();
        world = 0;
        Call::bridge::SetContext({pid, processStartTime, imageBase, world});
        if (!keepLastActor) lastActor = now;
        nextActor = nextAnchor = nextItems = nextInventory = nextLlamas = nextSites = nextChests = nextChestState = nextWorldObjects = nextVehicleOccupancy = nextLocalState = nextCameraFov = now;
        Unreal::resetSessionCaches();
    }

    void detach(Clock::time_point now) {
        if (memory) memory->detach();
        memory.reset();
        pid = 0;
        processStartTime = 0;
        imageBase = 0;
        agentState = AgentState::Unavailable;
        nextAgentQuery = now;
        resetWorld(now);
    }

    void connect(const RuntimeOptions& options, Clock::time_point now) {
        if (now < nextProcessScan) return;
        nextProcessScan = now + std::chrono::seconds(2);
        if (memory && (kill(pid, 0) == 0 || errno != ESRCH) && memory->attached()) return;
        if (memory) { std::cerr << "game process exited; waiting for a new process\n"; detach(now); }
        std::string imageName = options.processName;
        std::vector<pid_t> candidates = options.pid ? std::vector<pid_t>{options.pid} : Platform::Linux::findTargetPids(imageName);
        if (candidates.empty() && !options.pid && imageName == "FortniteClient-Win64-Shipping.exe") { imageName = "FortniteClient-Win64-Shipping_EAC_EOS.exe"; candidates = Platform::Linux::findTargetPids(imageName); }
        std::string status = "game process not found";
        for (const pid_t candidate : candidates) {
            std::string mapError;
            const auto imageCandidates = Platform::Linux::findPeImageCandidates(candidate, imageName, &mapError);
            if (imageCandidates.empty()) { status = mapError.empty() ? "loaded PE image mapping not ready" : mapError; continue; }
            std::string error;
            auto candidateMemory = Memory::attach(candidate, error);
            if (!candidateMemory) { status = error; continue; }
            std::optional<std::uint64_t> base;
            for (const std::uint64_t imageCandidate : imageCandidates) {
                if (validPeImage(*candidateMemory, imageCandidate)) { base = imageCandidate; break; }
            }
            if (!base) { status = "loaded PE image candidates did not expose a valid header"; continue; }
            memory = std::move(candidateMemory);
            pid = candidate;
            processStartTime = memory->startTime();
            imageBase = *base;
            nextAgentQuery = now;
            resetWorld(now);
            lastStatus.clear();
            std::cerr << "attached to PID " << pid << " at PE base 0x" << std::hex << imageBase << std::dec << " through winshipping-memory-driver\n";
            return;
        }
        if (status != lastStatus) { std::cerr << "waiting for " << imageName << ": " << status << '\n'; lastStatus = status; }
    }

    void refresh(const MenuSettings& settings, Clock::time_point now, bool debug) {
        if (!memory) return;
        auto stageStart = Clock::now();
        const auto logStage = [&stageStart, debug](const char* stage) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - stageStart).count();
            if (debug && elapsed >= 100) std::cerr << "linux slow refresh: " << stage << "=" << elapsed << "ms\n";
            stageStart = Clock::now();
        };
        if (chestScan.valid() && chestScan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            ChestScan completed = chestScan.get();
            if ((settings.chestIndicators || settings.cannonChestTeleport) && completed.pid == pid && completed.world == world && !completed.attached) nextChests = now + std::chrono::seconds(1);
            if ((settings.chestIndicators || settings.cannonChestTeleport) && completed.pid == pid && completed.world == world && completed.attached) {
                chests = completed.result.classVerified ? std::move(completed.result.lootChests) : std::vector<Chests::LootChest>{};
                nextChestState = now + Config::LootChestStateRefreshInterval;
            }
        }
        if (itemScan.valid() && itemScan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            ItemScan completed = itemScan.get();
            if (settings.itemOverlayEnabled && completed.pid == pid && completed.world == world && !completed.attached) nextItems = now + std::chrono::seconds(1);
            if (settings.itemOverlayEnabled && completed.pid == pid && completed.world == world && completed.attached) {
                groundItems = std::move(completed.result);
                nextItems = now + (groundItems->pendingActors ? std::chrono::milliseconds(100) : std::chrono::duration_cast<std::chrono::milliseconds>(Config::GroundItemRefreshInterval));
            }
        }
        if (worldObjectScan.valid() && worldObjectScan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            WorldObjectScan completed = worldObjectScan.get();
            if ((settings.vendingMachines || settings.closestVehicle) && completed.pid == pid && completed.world == world && !completed.attached) nextWorldObjects = now + std::chrono::seconds(1);
            if ((settings.vendingMachines || settings.closestVehicle) && completed.pid == pid && completed.world == world && completed.attached) {
                worldObjects = std::move(completed.result);
                nextVehicleOccupancy = now + Config::VehicleStateRefreshInterval;
            }
        }
        logStage("scan results");
        bool actorRefreshed{};
        if (now >= nextActor) {
            const auto found = Unreal::actorPositions(*memory, imageBase, !settings.ignoreIsABot);
            if (found) {
                if (world && found->world != world) resetWorld(now);
                world = found->world;
                Call::bridge::SetContext({pid, processStartTime, imageBase, world});
                snapshot = *found;
                lastActor = now;
                actorRefreshed = true;
            } else if (snapshot && now - lastActor >= SnapshotFailureGrace) {
                resetWorld(now, true);
            }
            nextActor = now + Config::ActorRefreshInterval;
        }
        logStage("actors");
        if (!snapshot) {
            if (now - lastActor >= std::chrono::seconds(5)) {
                std::cerr << "game world still unavailable; reconnecting memory device\n";
                detach(now);
                nextProcessScan = now;
            }
            return;
        }
        if (settings.boxes || settings.skeletons) {
            if (actorRefreshed) {
                boxTargets = Unreal::playerBoxTargets(*memory, *snapshot, boxTargets, settings.ignoreTeams);
                nextAnchor = now + Config::BoxAnchorRefreshInterval;
            } else if (now >= nextAnchor) {
                Unreal::refreshPlayerBoxTargets(*memory, boxTargets, snapshot->worldSeconds);
                nextAnchor = now + Config::BoxAnchorRefreshInterval;
            }
        } else boxTargets.clear();
        if (settings.skeletons && actorRefreshed) skeletons = Unreal::playerSkeletons(*memory, boxTargets);
        else if (!settings.skeletons) skeletons.clear();
        logStage("boxes");
        if (now >= nextLocalState) {
            vehicle = Unreal::currentVehicle(*memory, *snapshot);
            weapon = Unreal::currentWeapon(*memory, *snapshot);
            nextLocalState = now + Config::VehicleStateRefreshInterval;
        }
        logStage("local state");
        if (settings.itemOverlayEnabled && settings.itemHideOwnedOrBetter && now >= nextInventory) {
            const auto owned = Platform::Linux::Items::readOwnedItems(*memory, imageBase, *snapshot);
            inventoryAvailable = owned.has_value();
            if (owned) inventoryFilter.replace(*owned);
            else inventoryFilter.clear();
            nextInventory = now + std::chrono::milliseconds(250);
        } else if (!settings.itemOverlayEnabled || !settings.itemHideOwnedOrBetter) { inventoryFilter.clear(); inventoryAvailable = false; }
        logStage("inventory");
        if (settings.itemOverlayEnabled && now >= nextItems && !itemScan.valid()) {
            const pid_t scanPid = pid;
            const std::uint64_t scanBase = imageBase;
            const std::uint64_t scanWorld = world;
            const Unreal::ActorSnapshot scanSnapshot = *snapshot;
            itemScan = std::async(std::launch::async, [scanPid, scanBase, scanWorld, scanSnapshot]() {
                std::string error;
                auto scannerMemory = Memory::attach(scanPid, error);
                if (!scannerMemory) return ItemScan{scanPid, scanWorld, false, {}};
                return ItemScan{scanPid, scanWorld, true, Unreal::findGroundItems(*scannerMemory, scanBase, scanSnapshot)};
            });
        }
        else if (!settings.itemOverlayEnabled) { groundItems.reset(); itemMarkers.clear(); }
        if (settings.llamaMarkers && now >= nextLlamas) { llamas = Unreal::llamaPositions(*memory, *snapshot); nextLlamas = now + Config::LlamaMarkerRefreshInterval; }
        else if (!settings.llamaMarkers) llamas.clear();
        if (settings.debugPossibleChestSites && now >= nextSites) { sites = Chests::scan(*memory, imageBase, world, nullptr, Chests::ScanScope::PossibleSites).possibleSites; nextSites = now + Config::PossibleChestSiteRefreshInterval; }
        else if (!settings.debugPossibleChestSites) sites.clear();
        logStage("item and misc");
        if ((settings.chestIndicators || settings.cannonChestTeleport) && now >= nextChests && !chestScan.valid()) {
            const pid_t scanPid = pid;
            const std::uint64_t scanBase = imageBase;
            const std::uint64_t scanWorld = world;
            chestScan = std::async(std::launch::async, [scanPid, scanBase, scanWorld]() {
                std::string error;
                auto scannerMemory = Memory::attach(scanPid, error);
                if (!scannerMemory) return ChestScan{scanPid, scanWorld, false, {}};
                return ChestScan{scanPid, scanWorld, true, Chests::scan(*scannerMemory, scanBase, scanWorld, nullptr, Chests::ScanScope::LootChests)};
            });
            nextChests = now + ChestDiscoveryRefreshInterval;
        } else if (!settings.chestIndicators && !settings.cannonChestTeleport) chests.clear();
        else if (now >= nextChestState) { Chests::refreshLootChests(*memory, chests); nextChestState = now + Config::LootChestStateRefreshInterval; }
        logStage("chests");
        if ((settings.vendingMachines || settings.closestVehicle) && now >= nextWorldObjects && !worldObjectScan.valid()) {
            const pid_t scanPid = pid;
            const std::uint64_t scanBase = imageBase;
            const std::uint64_t scanWorld = world;
            worldObjectScan = std::async(std::launch::async, [scanPid, scanBase, scanWorld]() {
                std::string error;
                auto scannerMemory = Memory::attach(scanPid, error);
                if (!scannerMemory) return WorldObjectScan{scanPid, scanWorld, false, {}};
                return WorldObjectScan{scanPid, scanWorld, true, World::scan(*scannerMemory, scanBase, scanWorld)};
            });
            nextWorldObjects = now + std::chrono::seconds(2);
        } else if (!settings.vendingMachines && !settings.closestVehicle) worldObjects.clear();
        else if (settings.closestVehicle && now >= nextVehicleOccupancy) { World::refreshVehicleOccupancy(*memory, worldObjects); nextVehicleOccupancy = now + Config::VehicleStateRefreshInterval; }
        logStage("world objects");
    }

    void compose(const MenuSettings& settings, OverlayViewport viewport, Clock::time_point now, std::vector<Unreal::PlayerBox>& boxes, Vancar::Ui::UiDrawList& draw) {
        boxes.clear();
        draw.clear();
        if (!memory || !snapshot) return;
        const auto width = static_cast<std::uint16_t>(std::min(viewport.width, 65535U));
        const auto height = static_cast<std::uint16_t>(std::min(viewport.height, 65535U));
        if (settings.boxes) boxes = Unreal::projectPlayerBoxes(*memory, *snapshot, boxTargets, width, height);
        if (settings.aimEnabled && settings.aimFovCircle) {
            if (now >= nextCameraFov) { cameraFov = Unreal::cameraHorizontalFov(*memory, *snapshot); nextCameraFov = now + std::chrono::milliseconds(50); }
            if (cameraFov) {
                const auto radius = Aim::projectedFovCircleRadius(settings.aimFovDegrees, *cameraFov, viewport.width, viewport.height);
                if (radius) draw.addCircle(static_cast<int>(viewport.width / 2), static_cast<int>(viewport.height / 2), static_cast<unsigned>(*radius), 2, (rgbToA2R10G10B10({91, 214, 221}) & 0x3FFFFFFFU) | 0x80000000U);
            }
        }
        if (settings.skeletons) {
            const auto lines = Unreal::projectPlayerSkeletons(*memory, *snapshot, skeletons, width, height);
            for (const auto& line : lines) draw.addLine(line.x1, line.y1, line.x2, line.y2, 2, rgbToA2R10G10B10(Overlay::playerColor(line.downed, line.visible, settings.visibleColor, settings.occludedColor, settings.downedColor)));
        }
        if (settings.llamaMarkers) {
            const auto markers = Unreal::projectLlamaMarkers(*memory, *snapshot, llamas, width, height);
            for (const auto& marker : markers) draw.addLlamaMarker(marker.x, marker.y);
        }
        if (settings.debugPossibleChestSites) Chests::drawPossibleSites(draw, *memory, *snapshot, sites, width, height);
        if (settings.chestIndicators) Chests::drawLootChests(draw, Chests::projectLootChests(*memory, *snapshot, chests, settings.chestMaxDistanceMeters, settings.chestRareOnly, width, height));
        itemMarkers.clear();
        if (settings.itemOverlayEnabled && groundItems) {
            itemMarkers = Unreal::projectItemMarkers(*memory, *snapshot, *groundItems, settings.itemMaxDistanceMeters, settings.itemIncludeAmmo, settings.itemMinimumRarity, settings.itemExcludeSelectedRarityWeapons, width, height, settings.itemBlacklist, settings.itemKeywords, settings.itemKeywordTracers, settings.itemHideOwnedOrBetter && inventoryAvailable ? &inventoryFilter : nullptr);
            Ui::drawItemMarkers(draw, itemIcons, itemMarkers, viewport.width, viewport.height, settings.itemKeywordTracers);
        }
        if (settings.vendingMachines || settings.closestVehicle) {
            const auto markers = Unreal::projectWorldObjectMarkers(*memory, *snapshot, worldObjects, settings.vendingMachines, settings.vendingMinimumRarity, settings.vendingMaxDistanceMeters, settings.closestVehicle, settings.vehicleTypesEnabled, width, height);
            Ui::drawWorldObjectMarkers(draw, markers, viewport.width, viewport.height);
        }
    }
};

double smoothing(const MenuSettings& settings, const Session& session) {
    if (session.weapon) {
        const auto index = static_cast<std::size_t>(session.weapon->category);
        if (index < settings.weaponSmoothing.size() && settings.weaponSmoothing[index]) return *settings.weaponSmoothing[index];
    }
    if (session.vehicle && *session.vehicle && settings.vehicleSmoothing) return *settings.vehicleSmoothing;
    return settings.smoothing;
}

}

int run(const RuntimeOptions& options) {
    std::signal(SIGINT, stopSignal);
    std::signal(SIGTERM, stopSignal);
    const auto configPath = defaultMenuSettingsPath();
    std::cerr << "Linux menu settings path: " << (configPath.empty() ? "<unavailable>" : configPath.string()) << '\n';
    MenuSettings persistent;
    persistent.overlayRefreshRateHz = 60;
    std::vector<std::string> warnings;
    std::string error;
    if (!loadMenuSettings(configPath, persistent, warnings, error)) std::cerr << "Linux menu config: " << error << '\n';
    for (const auto& warning : warnings) std::cerr << "Linux menu config: " << warning << '\n';
    MenuSettings settings = persistent;
    settings.aimOutputMode = AimOutputMode::Mouse;
    settings.cannonChestTeleport = false;
    settings.vehicleFlyDebug = false;
    X11Overlay overlay;
    if (!overlay.start(options.windowTitle, error)) { std::cerr << "X11 overlay: " << error << '\n'; return 1; }
    if (options.window) overlay.setTargetWindow(options.window);
    Input input;
    if (!input.initialize(error)) { std::cerr << "X11 input: " << error << '\n'; return 1; }
    Ui::ControlMenu menu;
    Session session;
    VehicleFlight flight;
    std::vector<Unreal::PlayerBox> boxes;
    Vancar::Ui::UiDrawList draw;
    auto nextFrame = Clock::now();
    auto nextDebug = Clock::now() + std::chrono::seconds(2);
    auto lastLoop = Clock::now();
    std::chrono::milliseconds maxLoopGap{};
    bool lastBlacklistKey{};
    unsigned long lastWindow{};
    const auto logSlow = [&options](const char* phase, Clock::time_point start) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
        if (options.debug && elapsed >= 100) std::cerr << "linux slow: " << phase << "=" << elapsed << "ms\n";
    };
    const auto save = [&]() {
        std::string saveError;
        if (!saveMenuSettingsAtomic(configPath, persistent, saveError)) std::cerr << "Linux menu save: " << saveError << '\n';
    };
    while (!stopRequested && overlay.running()) {
        const auto now = Clock::now();
        maxLoopGap = std::max(maxLoopGap, std::chrono::duration_cast<std::chrono::milliseconds>(now - lastLoop));
        lastLoop = now;
        const auto viewport = overlay.viewport();
        const unsigned long window = overlay.targetWindow();
        if (window != lastWindow) { input.setTargetWindow(window); input.resetAimMovement(); lastWindow = window; nextFrame = now; }
        const auto inputStart = Clock::now();
        input.poll();
        logSlow("input", inputStart);
        Platform::InputState keys = input.targetFocused() ? input.state() : Platform::InputState{};
        if (!options.overlayOnly) session.connect(options, now);
        if (options.debug && session.pid && now >= session.nextAgentQuery) { session.agentState = queryAgent(session.pid); session.nextAgentQuery = now + std::chrono::seconds(2); }
        menu.setGameAttached(session.memory != nullptr);
        if (settings.menuEnabled && menu.update(keys, viewport.value_or(OverlayViewport{1920, 1080}), now, settings, persistent, save)) nextFrame = now;
        settings.aimOutputMode = AimOutputMode::Mouse;
        const auto refreshStart = Clock::now();
        if (session.memory) session.refresh(settings, now, options.debug);
        logSlow("refresh", refreshStart);
        VehicleFlightInput flightInput{};
        flightInput.context = {session.pid, session.processStartTime, session.imageBase, session.world};
        flightInput.controller = session.snapshot ? session.snapshot->localController : 0;
        flightInput.pawn = session.snapshot ? session.snapshot->localPawn : 0;
        flightInput.vehicle = session.vehicle.value_or(0);
        if (settings.cannonChestTeleport) flightInput.chests = session.chests;
        flightInput.speedMetersPerSecond = settings.cannonFlySpeedMetersPerSecond;
        if (input.targetFocused() && !menu.visible()) {
            flightInput.axes.forward = static_cast<std::int8_t>(keys.isDown(0x57) - keys.isDown(0x53));
            flightInput.axes.right = static_cast<std::int8_t>(keys.isDown(0x44) - keys.isDown(0x41));
            flightInput.axes.vertical = static_cast<std::int8_t>(keys.isDown(0x20) - keys.isDown(0xA0));
        }
        flightInput.chestFlight = settings.cannonChestTeleport && !options.overlayOnly;
        flightInput.directionalFlight = settings.vehicleFlyDebug && !options.overlayOnly;
        flightInput.updated = now;
        const int flightStatus = flight.tick(flightInput);
        if (menu.setCannonAgentStatus(flightStatus, viewport.value_or(OverlayViewport{1920, 1080}), settings)) nextFrame = now;
        const bool blacklistDown = keys.isDown(0x4F);
        if (blacklistDown && !lastBlacklistKey && !menu.visible() && settings.itemOverlayEnabled) {
            if (viewport) {
                const auto selected = Items::itemAtCrosshair(session.itemMarkers, static_cast<std::uint16_t>(viewport->width), static_cast<std::uint16_t>(viewport->height));
                if (selected && Items::addBlacklistItem(settings.itemBlacklist, *selected)) { Items::addBlacklistItem(persistent.itemBlacklist, *selected); save(); nextFrame = now; }
            }
        }
        lastBlacklistKey = blacklistDown;
        const auto aimStart = Clock::now();
        if (session.memory && session.snapshot && settings.aimEnabled && !menu.visible() && input.targetFocused() && keys.isDown(settings.aimKey)) {
            const bool forceHead = Aim::shotgunHeadOverride(settings.shotgunHeadAim, session.weapon);
            const auto result = Unreal::aimAtNearestPawn(*session.memory, *session.snapshot, smoothing(settings, session), settings.headAimRangeMeters, settings.aimFovDegrees, true, settings.ignoreTeams, false, forceHead, settings.ignoreDowned);
            if (result && result->target && result->activationDown && input.mouseReady()) input.sendAimMovement(result->outputPitch, result->outputYaw, settings.mouseDegreesPerCount);
            else input.resetAimMovement();
        } else {
            if (session.memory && session.snapshot) Unreal::aimAtNearestPawn(*session.memory, *session.snapshot, smoothing(settings, session), settings.headAimRangeMeters, settings.aimFovDegrees, false, settings.ignoreTeams, false, false, settings.ignoreDowned);
            input.resetAimMovement();
        }
        logSlow("aim", aimStart);
        if (viewport && now >= nextFrame) {
            const auto composeStart = Clock::now();
            session.compose(settings, *viewport, now, boxes, draw);
            logSlow("compose", composeStart);
            const auto submitStart = Clock::now();
            if (!overlay.submit(boxes, draw.empty() ? nullptr : &draw, settings.visibleColor, settings.occludedColor, settings.downedColor, settings.menuEnabled && menu.visible() ? &menu.frame() : nullptr)) { std::cerr << "X11 overlay submission failed\n"; break; }
            logSlow("submit", submitStart);
            nextFrame = now + App::overlayRefreshInterval(settings.overlayRefreshRateHz);
        }
        if (options.debug && now >= nextDebug) {
            std::cerr << "linux: pid=" << session.pid << " world=0x" << std::hex << session.world << std::dec << " actors=" << (session.snapshot ? session.snapshot->positions.size() : 0) << " boxes=" << boxes.size() << " items=" << (session.groundItems ? session.groundItems->positions.size() : 0) << " item_markers=" << session.itemMarkers.size() << " chests=" << session.chests.size() << " world_objects=" << session.worldObjects.size() << " max_gap_ms=" << maxLoopGap.count() << " window=0x" << std::hex << window << std::dec << " agent=" << agentStateName(session.agentState) << " focus=" << input.targetFocused() << " aim_key=" << keys.isDown(settings.aimKey) << " mouse_ready=" << input.mouseReady() << " weapon=" << (session.weapon ? Unreal::weaponCategoryName(session.weapon->category) : "unreadable") << " world_seconds=" << (session.snapshot ? session.snapshot->worldSeconds : 0.0) << " first_render=" << (session.snapshot && !session.snapshot->positions.empty() ? session.snapshot->positions.front().lastRenderTime : 0.0F) << '\n';
            maxLoopGap = {};
            nextDebug = now + std::chrono::seconds(2);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    VehicleFlightInput stoppedFlight{};
    stoppedFlight.context = {session.pid, session.processStartTime, session.imageBase, session.world};
    stoppedFlight.pawn = session.snapshot ? session.snapshot->localPawn : 0;
    stoppedFlight.vehicle = session.vehicle.value_or(0);
    stoppedFlight.updated = Clock::now();
    flight.tick(stoppedFlight);
    session.detach(Clock::now());
    overlay.stop();
    return 0;
}

}
