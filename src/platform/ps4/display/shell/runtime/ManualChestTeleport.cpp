#include "platform/ps4/display/shell/runtime/ManualChestTeleport.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CannonScanner.hpp"
#include "platform/ps4/agent/ChestEligibility.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/agent/PlayerAvoidance.hpp"
#include "platform/ps4/display/shell/runtime/CannonParkingPlan.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"
#include "platform/ps4/display/shell/runtime/WallClock.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iterator>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::ManualChestTimingStats g_shellManualChestTimingStats{UINT64_C(0x57534d43544d3031)};

namespace Winshipping::Ps4::Shell {
namespace {

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }
bool pointer(std::uint64_t address) { return address >= 0x10000 && address <= 0x00007FFFFFFFFFFFULL && (address & 7) == 0; }
bool finite(const Overlay::Vector3& point) { return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && __builtin_fabs(point.x) < 1e8 && __builtin_fabs(point.y) < 1e8 && __builtin_fabs(point.z) < 1e8; }
constexpr double MaximumVehicleDriftCentimeters = 25.0;
constexpr double MinimumParkClearanceCentimeters = 150.0;
constexpr double MaximumSettlingDriftCentimeters = 5.0;
constexpr Overlay::Vector3 CannonExitOffset{-120.0, 0.0, 84.0};
enum : std::uint32_t { ParkRootUnreadable = 1, ParkRootChanged = 2, ParkPositionDrift = 3, ParkRotationDrift = 4, ChestClassUnreadable = 5, ChestClassChanged = 6, ChestRootUnreadable = 7, ChestPositionDrift = 8, ChestNotFarmable = 9, SettleTimeout = 10, ExitNotReachable = 11, TeleportRejected = 12 };

struct BoundsArguments { std::uint8_t colliding{1}; std::array<std::uint8_t, 7> padding{}; Overlay::Vector3 origin{}; Overlay::Vector3 extent{}; std::uint8_t includeChildren{1}; std::array<std::uint8_t, 7> tail{}; };
struct TeleportArguments { Overlay::Vector3 destination{}; Agent::Rotator rotation{}; std::uint8_t result{}; std::array<std::uint8_t, 7> tail{}; };
static_assert(sizeof(BoundsArguments) == 0x40 && offsetof(BoundsArguments, origin) == 0x8 && offsetof(BoundsArguments, extent) == 0x20 && offsetof(BoundsArguments, includeChildren) == 0x38);
static_assert(sizeof(TeleportArguments) == 0x38 && offsetof(TeleportArguments, result) == 0x30);

bool hasLocalPawn(ProcessMemory& memory, const WorldProbe& world) {
    std::uint64_t gameInstance{};
    std::uint64_t players{};
    std::uint64_t localPlayer{};
    std::uint64_t controller{};
    std::uint64_t pawn{};
    return read(memory, world.world + Offsets::WorldOwningGameInstance, gameInstance) && pointer(gameInstance) && read(memory, gameInstance + Offsets::GameInstanceLocalPlayers, players) && pointer(players) && read(memory, players, localPlayer) && pointer(localPlayer) && read(memory, localPlayer + Offsets::LocalPlayerPlayerController, controller) && pointer(controller) && read(memory, controller + Offsets::PlayerControllerAcknowledgedPawn, pawn) && pointer(pawn);
}

WinshippingManualTeleportStatus scanStatus(Agent::CallStatus status, bool pawnPresent) {
    if (status == Agent::CallStatus::NoWorld) return WINSHIPPING_MANUAL_WAIT_MATCH;
    if (status == Agent::CallStatus::NoCannon) return pawnPresent ? WINSHIPPING_MANUAL_ENTER_VEHICLE : WINSHIPPING_MANUAL_WAIT_MATCH;
    if (status == Agent::CallStatus::NoChest) return WINSHIPPING_MANUAL_NO_CHEST;
    if (status == Agent::CallStatus::PlayerNearby) return WINSHIPPING_MANUAL_PLAYER_NEARBY;
    if (status == Agent::CallStatus::PlayerDataUnavailable) return WINSHIPPING_MANUAL_PLAYER_DATA;
    if (status == Agent::CallStatus::WrongBuild) return WINSHIPPING_MANUAL_WRONG_BUILD;
    return WINSHIPPING_MANUAL_RETRY;
}

}

void ManualChestTeleport::reset() {
    phase_ = Phase::Search;
    target_ = {};
    cannonVehicle_ = false;
    vehicleRoot_ = 0;
    chestInteraction_.reset();
    vehicleInteraction_.reset();
    awaiting_ = false;
    status_ = WINSHIPPING_MANUAL_WAIT_MATCH;
    cycleStartedAt_ = {};
    phaseEnteredAt_ = {};
    settleStableSince_ = {};
    settleDeadline_ = {};
}

void ManualChestTeleport::fail(std::chrono::steady_clock::time_point now, WinshippingManualTeleportStatus status, std::uint32_t detail) {
    const std::uint64_t sequence = __atomic_load_n(&g_shellManualChestTimingStats.failureCount, __ATOMIC_RELAXED) + 1;
    auto& record = g_shellManualChestTimingStats.failureRecords[(sequence - 1) % std::size(g_shellManualChestTimingStats.failureRecords)];
    record = {sequence, static_cast<std::uint32_t>(phase_), detail, static_cast<std::int32_t>(status), 0, plannedParkLocation_, parkedRootLocation_, target_.chestLocation, plannedParkRotation_.yaw};
    __atomic_store_n(&g_shellManualChestTimingStats.failureCount, sequence, __ATOMIC_RELEASE);
    const bool badPlacement = detail == ParkPositionDrift || detail == SettleTimeout || detail == ExitNotReachable || detail == TeleportRejected;
    if (badPlacement && pointer(target_.chest)) blacklistedChests_.insert(target_.chest);
    __atomic_store_n(&g_shellManualChestTimingStats.blacklistedChestCount, blacklistedChests_.size(), __ATOMIC_RELEASE);
    skipChest_ = target_.chest;
    skipUntil_ = now + std::chrono::seconds(20);
    reset();
    nextSearch_ = now + (badPlacement ? std::chrono::milliseconds(100) : std::chrono::milliseconds(2000));
    status_ = status;
}

void ManualChestTeleport::complete(const MenuSettings& settings, std::chrono::steady_clock::time_point now) {
    const std::uint32_t floor = std::min<std::uint32_t>(settings.teleportDelayFloorMs, 10000);
    const std::uint32_t ceiling = std::clamp<std::uint32_t>(settings.teleportDelayCeilingMs, floor, 10000);
    const std::uint32_t span = ceiling - floor + 1;
    const std::uint32_t delay = floor + static_cast<std::uint32_t>(now.time_since_epoch().count() % span);
    skipChest_ = target_.chest;
    skipUntil_ = now + std::chrono::seconds(20);
    lastCompletedAt_ = now;
    __atomic_store_n(&g_shellManualChestTimingStats.configuredDelayMilliseconds, delay, __ATOMIC_RELEASE);
    reset();
    nextSearch_ = now + std::chrono::milliseconds(delay);
    status_ = delay ? WINSHIPPING_MANUAL_WAIT_DELAY : WINSHIPPING_MANUAL_SEARCHING;
}

bool ManualChestTeleport::rootState(ProcessMemory& memory, std::uint64_t actor, std::uint64_t& root, Overlay::Vector3& location, Agent::Rotator* rotation) const {
    std::uint64_t parent{};
    if (!pointer(actor) || !read(memory, actor + Offsets::ActorRootComponent, root) || !pointer(root) || !read(memory, root + Offsets::SceneComponentAttachParent, parent) || parent || !read(memory, root + Offsets::SceneComponentRelativeLocation, location) || !finite(location)) return false;
    if (rotation && (!read(memory, root + Offsets::SceneComponentRelativeRotation, *rotation) || !std::isfinite(rotation->pitch) || !std::isfinite(rotation->yaw) || !std::isfinite(rotation->roll))) return false;
    return true;
}

bool ManualChestTeleport::chestValid(ProcessMemory& memory, std::uint32_t* detail) const {
    std::uint64_t type{};
    std::uint64_t root{};
    Overlay::Vector3 location{};
    if (!read(memory, target_.chest + Offsets::ObjectClass, type)) { if (detail) *detail = ChestClassUnreadable; return false; }
    if (type != target_.chestClass) { if (detail) *detail = ChestClassChanged; return false; }
    if (!rootState(memory, target_.chest, root, location)) { if (detail) *detail = ChestRootUnreadable; return false; }
    if (Agent::distanceSquared(location, target_.chestLocation) >= 10000.0) { if (detail) *detail = ChestPositionDrift; return false; }
    if (!Agent::farmableChest(memory, target_.chest)) { if (detail) *detail = ChestNotFarmable; return false; }
    return true;
}

bool ManualChestTeleport::parkedVehicleState(ProcessMemory& memory, Overlay::Vector3& location, std::uint32_t* detail) const {
    std::uint64_t root{};
    if (!rootState(memory, target_.vehicle, root, location)) { if (detail) *detail = ParkRootUnreadable; return false; }
    if (root != vehicleRoot_) { if (detail) *detail = ParkRootChanged; return false; }
    if (!settledParkPosition(plannedParkLocation_, location, cannonVehicle_ ? 200.0 : 100.0)) { if (detail) *detail = ParkPositionDrift; return false; }
    return true;
}

bool ManualChestTeleport::contextValid(ProcessMemory& memory, const WorldProbe& world) const {
    std::uint64_t gameState{};
    std::uint64_t pawn{};
    std::uint64_t vehicleType{};
    return world.world == target_.world && world.gameState == target_.gameState && read(memory, world.world + Offsets::WorldGameState, gameState) && gameState == target_.gameState && read(memory, target_.controller + Offsets::PlayerControllerAcknowledgedPawn, pawn) && pawn == target_.pawn && read(memory, target_.vehicle + Offsets::ObjectClass, vehicleType) && vehicleType == target_.vehicleClass;
}

bool ManualChestTeleport::playersClear(ProcessMemory& memory, const WorldProbe& world, const MenuSettings& settings, WinshippingManualTeleportStatus* failureStatus) const {
    if (!settings.chestPlayerAvoidance) return true;
    const auto players = Agent::otherPlayerPositions(memory, world, target_.pawn);
    if (!players) {
        if (failureStatus) *failureStatus = WINSHIPPING_MANUAL_PLAYER_DATA;
        return false;
    }
    if (Agent::playerNearChest(*players, target_.chestLocation, settings.chestPlayerAvoidanceMeters)) {
        if (failureStatus) *failureStatus = WINSHIPPING_MANUAL_PLAYER_NEARBY;
        return false;
    }
    return true;
}

bool ManualChestTeleport::submit(std::uint64_t actor, std::uint64_t actorClass, std::uint32_t index, const char* function, std::uint32_t span, const void* arguments, std::size_t size, std::chrono::steady_clock::time_point now) {
    if (!pointer(actor) || !pointer(actorClass) || !arguments || size > Agent::MaximumReflectedParameters || std::strlen(function) >= sizeof(Agent::ReflectedCall::function)) return false;
    Agent::ReflectedCall call{};
    call.imageBase = target_.imageBase;
    call.world = target_.world;
    call.controller = target_.controller;
    call.pawn = target_.pawn;
    call.target = actor;
    call.guardObject = actor;
    call.guardClass = actorClass;
    call.functionIndex = index;
    call.parameterSize = span;
    std::memcpy(call.owner, "Actor", sizeof("Actor"));
    std::memcpy(call.function, function, std::strlen(function) + 1);
    std::memcpy(call.parameters, arguments, size);
    if (shell_agent_submit_reflected(&call, sizeof(call)) != 1) return false;
    awaiting_ = true;
    phaseDeadline_ = now + std::chrono::seconds(3);
    return true;
}

int ManualChestTeleport::result(Agent::ReflectedCall& call, std::chrono::steady_clock::time_point now) {
    int status{};
    const int received = shell_agent_take_reflected_result(&call, sizeof(call), &status);
    if (received == 0 && now < phaseDeadline_) return 0;
    awaiting_ = false;
    if (received == 1 && status == static_cast<int>(Agent::CallStatus::WrongBuild)) status_ = WINSHIPPING_MANUAL_WRONG_BUILD;
    else if (received != 1 || status != static_cast<int>(Agent::CallStatus::Ok)) status_ = WINSHIPPING_MANUAL_RETRY;
    return received == 1 && status == static_cast<int>(Agent::CallStatus::Ok) ? 1 : -1;
}

bool ManualChestTeleport::requestBounds(std::uint64_t actor, std::uint64_t actorClass, Phase next, std::chrono::steady_clock::time_point now) {
    BoundsArguments args{};
    if (!submit(actor, actorClass, 0x681, "GetActorBounds", 0x40, &args, sizeof(args), now)) return false;
    phase_ = next;
    return true;
}

bool ManualChestTeleport::requestTeleport(std::uint64_t actor, std::uint64_t actorClass, const Overlay::Vector3& destination, const Agent::Rotator& rotation, Phase next, std::chrono::steady_clock::time_point now) {
    if (!finite(destination)) return false;
    TeleportArguments args{};
    args.destination = destination;
    args.rotation = rotation;
    if (!submit(actor, actorClass, 0x6d2, "K2_TeleportTo", 0x38, &args, sizeof(args), now)) return false;
    phase_ = next;
    return true;
}

bool ManualChestTeleport::parseBounds(const Agent::ReflectedCall& call, ActorBounds& bounds) const {
    BoundsArguments args{};
    std::memcpy(&args, call.parameters, sizeof(args));
    bounds = {args.origin, args.extent};
    return validActorBounds(bounds);
}

void ManualChestTeleport::tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const MenuSettings& settings, std::chrono::steady_clock::time_point now) {
    const Phase prior = phase_;
    const auto started = cycleStartedAt_;
    const auto entered = phaseEnteredAt_;
    tickImpl(memory, imageBase, world, settings, now);
    if (prior == Phase::Search && phase_ != Phase::Search) {
        cycleStartedAt_ = now;
        phaseEnteredAt_ = now;
        for (auto& duration : g_shellManualChestTimingStats.phaseMicroseconds) __atomic_store_n(&duration, 0, __ATOMIC_RELAXED);
        return;
    }
    if (prior == phase_ || started == std::chrono::steady_clock::time_point{}) return;
    if (entered != std::chrono::steady_clock::time_point{} && now >= entered) __atomic_add_fetch(&g_shellManualChestTimingStats.phaseMicroseconds[static_cast<std::size_t>(prior)], static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(now - entered).count()), __ATOMIC_RELAXED);
    if (phase_ == Phase::Search) {
        if (now >= started) __atomic_store_n(&g_shellManualChestTimingStats.lastCycleMicroseconds, static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(now - started).count()), __ATOMIC_RELEASE);
        __atomic_add_fetch(&g_shellManualChestTimingStats.cycles, 1, __ATOMIC_RELAXED);
        if (status_ == WINSHIPPING_MANUAL_SEARCHING || status_ == WINSHIPPING_MANUAL_WAIT_DELAY) __atomic_add_fetch(&g_shellManualChestTimingStats.completions, 1, __ATOMIC_RELAXED);
        else __atomic_add_fetch(&g_shellManualChestTimingStats.failures, 1, __ATOMIC_RELAXED);
        cycleStartedAt_ = {};
        phaseEnteredAt_ = {};
    } else phaseEnteredAt_ = now;
}

void ManualChestTeleport::tickImpl(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const MenuSettings& settings, std::chrono::steady_clock::time_point now) {
    if (blacklistWorld_ != world.world || blacklistGameState_ != world.gameState) {
        blacklistedChests_.clear();
        blacklistWorld_ = world.world;
        blacklistGameState_ = world.gameState;
        skipChest_ = 0;
        skipUntil_ = {};
        lastCompletedAt_ = {};
        __atomic_store_n(&g_shellManualChestTimingStats.blacklistedChestCount, 0, __ATOMIC_RELEASE);
    }
    if (!settings.cannonChestTeleport || !settings.manualChestTeleport) { reset(); status_ = WINSHIPPING_MANUAL_OFF; return; }
    if (settings.nearbyChestInteractDebug || settings.vehicleInteractDebug) { reset(); status_ = WINSHIPPING_MANUAL_PAUSED_DEBUG; return; }
    if (!shell_agent_legacy_teleport_disabled()) {
        const bool interrupted = phase_ != Phase::Search;
        const bool keepStatus = now < nextSearch_ && (status_ == WINSHIPPING_MANUAL_CONTEXT_CHANGED || status_ == WINSHIPPING_MANUAL_GATE_LOST);
        const auto previousStatus = status_;
        reset();
        if (interrupted) nextSearch_ = now + std::chrono::seconds(2);
        status_ = interrupted ? WINSHIPPING_MANUAL_GATE_LOST : keepStatus ? previousStatus : WINSHIPPING_MANUAL_WAIT_AGENT;
        return;
    }
    if (phase_ != Phase::Search && (imageBase != target_.imageBase || !contextValid(memory, world))) {
        reset();
        nextSearch_ = now + std::chrono::seconds(2);
        status_ = WINSHIPPING_MANUAL_CONTEXT_CHANGED;
        return;
    }
    if (phase_ == Phase::Search) {
        if (now < nextSearch_) return;
        status_ = WINSHIPPING_MANUAL_SEARCHING;
        Agent::ReflectedCall stale{};
        int staleStatus{};
        (void)shell_agent_take_reflected_result(&stale, sizeof(stale), &staleStatus);
        nextSearch_ = now + std::chrono::milliseconds(500);
        const auto scanStarted = wallClockNow();
        const auto selected = Agent::scanCannonTarget(memory, imageBase, now < skipUntil_ ? skipChest_ : 0, scanOffset_++, settings.chestPlayerAvoidance ? static_cast<std::uint32_t>(settings.chestPlayerAvoidanceMeters) : 0, settings.avoidRareChests, false, &blacklistedChests_);
        const auto scanDuration = std::chrono::duration_cast<std::chrono::microseconds>(wallClockNow() - scanStarted).count();
        if (scanDuration >= 0) {
            __atomic_store_n(&g_shellManualChestTimingStats.lastScanMicroseconds, static_cast<std::uint64_t>(scanDuration), __ATOMIC_RELEASE);
            const std::uint64_t longest = __atomic_load_n(&g_shellManualChestTimingStats.maximumScanMicroseconds, __ATOMIC_RELAXED);
            if (static_cast<std::uint64_t>(scanDuration) > longest) __atomic_store_n(&g_shellManualChestTimingStats.maximumScanMicroseconds, static_cast<std::uint64_t>(scanDuration), __ATOMIC_RELEASE);
        }
        __atomic_add_fetch(&g_shellManualChestTimingStats.scanCalls, 1, __ATOMIC_RELAXED);
        if (!selected.target || selected.status != Agent::CallStatus::Ok) { status_ = scanStatus(selected.status, selected.status == Agent::CallStatus::NoCannon && hasLocalPawn(memory, world)); return; }
        if (lastCompletedAt_ != std::chrono::steady_clock::time_point{} && now >= lastCompletedAt_) __atomic_store_n(&g_shellManualChestTimingStats.lastCompletionToTargetMicroseconds, static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(now - lastCompletedAt_).count()), __ATOMIC_RELEASE);
        if (selected.target->characterVehicle) { status_ = WINSHIPPING_MANUAL_UNSUPPORTED_VEHICLE; return; }
        target_ = *selected.target;
        Agent::GameObjects objects(memory, imageBase);
        cannonVehicle_ = objects.valid() && objects.isA(target_.vehicle, "FortAthenaSKPushCannon");
        status_ = WINSHIPPING_MANUAL_ACTIVE;
        std::uint64_t vehicleRoot{};
        if (!rootState(memory, target_.vehicle, vehicleRoot, vehicleRootLocation_, &vehicleRotation_)) { fail(now); return; }
        vehicleRoot_ = vehicleRoot;
        if (!requestBounds(target_.chest, target_.chestClass, Phase::ChestBounds, now)) { fail(now); return; }
        return;
    }
    Agent::ReflectedCall call{};
    std::uint64_t root{};
    Overlay::Vector3 location{};
    if (phase_ == Phase::VehicleBounds || phase_ == Phase::ChestBounds || phase_ == Phase::Park || phase_ == Phase::ParkBounds || phase_ == Phase::PawnBounds || phase_ == Phase::Approach || phase_ == Phase::Return) {
        const int received = result(call, now);
        if (received == 0) return;
        if (received < 0) { fail(now, status_); return; }
    }
    if (phase_ == Phase::ChestBounds) {
        if (!chestValid(memory)) { fail(now, WINSHIPPING_MANUAL_CHEST_CHANGED); return; }
        if (!parseBounds(call, chestBounds_)) { fail(now, WINSHIPPING_MANUAL_BAD_BOUNDS); return; }
        if (!rootState(memory, target_.vehicle, root, vehicleRootLocation_, &vehicleRotation_) || root != vehicleRoot_ || !requestBounds(target_.vehicle, target_.vehicleClass, Phase::VehicleBounds, now)) { fail(now); return; }
    } else if (phase_ == Phase::VehicleBounds) {
        if (!chestValid(memory)) { fail(now, WINSHIPPING_MANUAL_CHEST_CHANGED); return; }
        if (!parseBounds(call, vehicleBounds_)) { fail(now, WINSHIPPING_MANUAL_BAD_BOUNDS); return; }
        std::uint64_t mountedVehicle{};
        if (!read(memory, target_.pawn + Offsets::PlayerPawnCurrentVehicle, mountedVehicle) || mountedVehicle != target_.vehicle) { fail(now, WINSHIPPING_MANUAL_CONTEXT_CHANGED); return; }
        WinshippingManualTeleportStatus playerStatus{WINSHIPPING_MANUAL_RETRY};
        if (!playersClear(memory, world, settings, &playerStatus)) { fail(now, playerStatus); return; }
        Overlay::Vector3 currentVehicleRoot{};
        Agent::Rotator currentVehicleRotation{};
        if (!rootState(memory, target_.vehicle, root, currentVehicleRoot, &currentVehicleRotation) || root != vehicleRoot_ || Agent::distanceSquared(currentVehicleRoot, vehicleRootLocation_) > MaximumVehicleDriftCentimeters * MaximumVehicleDriftCentimeters) { fail(now, WINSHIPPING_MANUAL_CONTEXT_CHANGED); return; }
        vehicleRootLocation_ = currentVehicleRoot;
        vehicleRotation_ = currentVehicleRotation;
        std::optional<Overlay::Vector3> destination;
        Agent::Rotator plannedRotation = vehicleRotation_;
        if (cannonVehicle_) {
            Agent::Rotator chestRotation{};
            if (!rootState(memory, target_.chest, root, location, &chestRotation)) { fail(now, WINSHIPPING_MANUAL_CHEST_CHANGED); return; }
            const auto plan = planCannonParking(vehicleBounds_, vehicleRootLocation_, vehicleRotation_.yaw, chestBounds_, target_.chestLocation, chestRotation.yaw, CannonExitOffset);
            if (plan) { destination = plan->rootLocation; plannedRotation.yaw = plan->yawDegrees; }
        } else destination = parkedVehicleDestination(vehicleBounds_, vehicleRootLocation_, chestBounds_);
        if (!destination) { fail(now, WINSHIPPING_MANUAL_NO_PARK); return; }
        plannedParkLocation_ = *destination;
        plannedParkRotation_ = plannedRotation;
        if (!requestTeleport(target_.vehicle, target_.vehicleClass, *destination, plannedRotation, Phase::Park, now)) fail(now, WINSHIPPING_MANUAL_CALL_BUSY);
    } else if (phase_ == Phase::Park) {
        std::uint32_t detail{};
        if (call.parameters[0x30] != 1) { fail(now, WINSHIPPING_MANUAL_RETRY, TeleportRejected); return; }
        if (!parkedVehicleState(memory, parkedRootLocation_, &detail) || !chestValid(memory, &detail)) { fail(now, WINSHIPPING_MANUAL_RETRY, detail); return; }
        settleReferenceLocation_ = parkedRootLocation_;
        settleStableSince_ = now;
        settleDeadline_ = now + std::chrono::milliseconds(1500);
        phase_ = Phase::ParkSettle;
    } else if (phase_ == Phase::ParkSettle) {
        std::uint32_t detail{};
        if (!parkedVehicleState(memory, parkedRootLocation_, &detail) || !chestValid(memory, &detail)) { fail(now, WINSHIPPING_MANUAL_RETRY, detail); return; }
        if (now >= settleDeadline_) { fail(now, WINSHIPPING_MANUAL_NO_PARK, SettleTimeout); return; }
        if (Agent::distanceSquared(parkedRootLocation_, settleReferenceLocation_) > MaximumSettlingDriftCentimeters * MaximumSettlingDriftCentimeters) { settleReferenceLocation_ = parkedRootLocation_; settleStableSince_ = now; }
        if (now - settleStableSince_ >= std::chrono::milliseconds(150)) {
            if (cannonVehicle_) {
                vehicleInteraction_.reset();
                phase_ = Phase::Exit;
                phaseDeadline_ = now + std::chrono::seconds(5);
            } else if (!requestBounds(target_.vehicle, target_.vehicleClass, Phase::ParkBounds, now)) fail(now);
        }
    } else if (phase_ == Phase::ParkBounds) {
        std::uint32_t detail{};
        if (!parseBounds(call, parkedBounds_) || !parkedVehicleState(memory, parkedRootLocation_, &detail) || !chestValid(memory, &detail)) { fail(now, WINSHIPPING_MANUAL_RETRY, detail); return; }
        if (Agent::distanceSquared(parkedRootLocation_, settleReferenceLocation_) > MaximumSettlingDriftCentimeters * MaximumSettlingDriftCentimeters) {
            if (now >= settleDeadline_) { fail(now, WINSHIPPING_MANUAL_NO_PARK); return; }
            settleReferenceLocation_ = parkedRootLocation_;
            settleStableSince_ = now;
            phase_ = Phase::ParkSettle;
            return;
        }
        if (cannonVehicle_ || horizontalBoundsClearance(parkedBounds_, chestBounds_) < MinimumParkClearanceCentimeters) { fail(now, WINSHIPPING_MANUAL_NO_PARK); return; }
        vehicleInteraction_.reset();
        phase_ = Phase::Exit;
        phaseDeadline_ = now + std::chrono::seconds(5);
    } else if (phase_ == Phase::Exit) {
        std::uint32_t detail{};
        if (!chestValid(memory, &detail) || !parkedVehicleState(memory, parkedRootLocation_, &detail)) { fail(now, WINSHIPPING_MANUAL_RETRY, detail); return; }
        vehicleInteraction_.tick(memory, imageBase, world, nullptr, true, now, VehicleInteractDebug::Mode::Exit, target_.vehicle);
        if (vehicleInteraction_.failed() || now >= phaseDeadline_) { fail(now); return; }
        if (vehicleInteraction_.completed()) {
            if (!rootState(memory, target_.pawn, root, exitLocation_, &pawnRotation_) || Agent::distanceSquared(exitLocation_, parkedRootLocation_) > 350.0 * 350.0) { fail(now); return; }
            if (cannonVehicle_) {
                if (Agent::distanceSquared(exitLocation_, target_.chestLocation) > 198.0 * 198.0) { fail(now, WINSHIPPING_MANUAL_NO_PARK, ExitNotReachable); return; }
                chestInteraction_.reset();
                phase_ = Phase::Interact;
                phaseDeadline_ = now + std::chrono::seconds(15);
                return;
            }
            std::uint64_t pawnClass{};
            if (!read(memory, target_.pawn + Offsets::ObjectClass, pawnClass) || !requestBounds(target_.pawn, pawnClass, Phase::PawnBounds, now)) fail(now);
        }
    } else if (phase_ == Phase::PawnBounds) {
        if (!chestValid(memory)) { fail(now); return; }
        WinshippingManualTeleportStatus playerStatus{WINSHIPPING_MANUAL_RETRY};
        if (!parseBounds(call, pawnBounds_) || !playersClear(memory, world, settings, &playerStatus)) { fail(now, playerStatus); return; }
        const auto destination = chestApproachDestination(pawnBounds_, exitLocation_, chestBounds_, target_.chestLocation, parkedRootLocation_);
        std::uint64_t pawnClass{};
        if (!destination || Agent::distanceSquared(*destination, target_.chestLocation) > 198.0 * 198.0 || !read(memory, target_.pawn + Offsets::ObjectClass, pawnClass) || !requestTeleport(target_.pawn, pawnClass, *destination, pawnRotation_, Phase::Approach, now)) fail(now);
    } else if (phase_ == Phase::Approach) {
        WinshippingManualTeleportStatus playerStatus{WINSHIPPING_MANUAL_RETRY};
        if (call.parameters[0x30] != 1) { fail(now, WINSHIPPING_MANUAL_PAWN_MOVE_REJECTED); return; }
        if (!rootState(memory, target_.pawn, root, approachLocation_) || Agent::distanceSquared(approachLocation_, target_.chestLocation) > 198.0 * 198.0) { fail(now, WINSHIPPING_MANUAL_PAWN_MOVE_CORRECTED); return; }
        if (!chestValid(memory) || !playersClear(memory, world, settings, &playerStatus)) { fail(now, playerStatus); return; }
        chestInteraction_.reset();
        phase_ = Phase::Interact;
        phaseDeadline_ = now + std::chrono::seconds(15);
    } else if (phase_ == Phase::Interact) {
        if (!rootState(memory, target_.chest, root, location)) { fail(now); return; }
        ActorProbeResult actors{};
        ActorProbeEntry entry{};
        entry.actor = target_.chest;
        entry.type = target_.chestClass;
        entry.root = root;
        entry.kind = ActorKind::Chest;
        entry.relativePosition = target_.chestLocation;
        entry.unattached = true;
        actors.actors.push_back(entry);
        std::uint8_t searched{};
        if (!read(memory, target_.chest + Offsets::BuildingContainerSearchedFlags, searched) || now >= phaseDeadline_) { fail(now); return; }
        if (!(searched & Offsets::BuildingContainerSearchedMask)) {
            WinshippingManualTeleportStatus playerStatus{WINSHIPPING_MANUAL_RETRY};
            if (!playersClear(memory, world, settings, &playerStatus)) { fail(now, playerStatus); return; }
            if (!chestInteraction_.failed()) chestInteraction_.tick(memory, imageBase, world, &actors, true, now, target_.chest);
            if (chestInteraction_.failed() && (!read(memory, target_.chest + Offsets::BuildingContainerSearchedFlags, searched) || !(searched & Offsets::BuildingContainerSearchedMask))) { fail(now); return; }
        }
        if (searched & Offsets::BuildingContainerSearchedMask) {
            chestInteraction_.tick(memory, imageBase, world, &actors, false, now, target_.chest);
            if (chestInteraction_.busy()) return;
        }
        if ((searched & Offsets::BuildingContainerSearchedMask) || chestInteraction_.opened()) {
            if (cannonVehicle_) {
                vehicleInteraction_.reset();
                phase_ = Phase::Enter;
                phaseDeadline_ = now + std::chrono::seconds(6);
                return;
            }
            std::uint64_t pawnClass{};
            if (!read(memory, target_.pawn + Offsets::ObjectClass, pawnClass) || !requestTeleport(target_.pawn, pawnClass, exitLocation_, pawnRotation_, Phase::Return, now)) fail(now);
        }
    } else if (phase_ == Phase::Return) {
        if (call.parameters[0x30] != 1 || !rootState(memory, target_.pawn, root, location) || Agent::distanceSquared(location, exitLocation_) > 100.0 * 100.0 || Agent::distanceSquared(location, parkedRootLocation_) > 350.0 * 350.0) { fail(now); return; }
        vehicleInteraction_.reset();
        phase_ = Phase::Enter;
        phaseDeadline_ = now + std::chrono::seconds(6);
    } else if (phase_ == Phase::Enter) {
        if (!rootState(memory, target_.vehicle, root, location)) { fail(now); return; }
        ActorProbeResult actors{};
        ActorProbeEntry entry{};
        entry.actor = target_.vehicle;
        entry.type = target_.vehicleClass;
        entry.root = root;
        entry.kind = ActorKind::Vehicle;
        entry.relativePosition = parkedRootLocation_;
        entry.unattached = true;
        actors.actors.push_back(entry);
        vehicleInteraction_.tick(memory, imageBase, world, &actors, true, now, VehicleInteractDebug::Mode::Enter, target_.vehicle);
        if (vehicleInteraction_.failed() || now >= phaseDeadline_) { fail(now); return; }
        if (vehicleInteraction_.completed()) complete(settings, now);
    }
}

}
