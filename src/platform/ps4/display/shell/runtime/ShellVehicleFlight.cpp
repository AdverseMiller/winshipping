#include "platform/ps4/display/shell/runtime/ShellVehicleFlight.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/ChestEligibility.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/agent/TeleportDelay.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"
#include "platform/ps4/display/shell/runtime/RemoteTarget.hpp"
#include "platform/ps4/display/shell/runtime/WallClock.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::ShellVehicleFlightStats g_shellVehicleFlightStats{};

namespace Winshipping::Ps4::Shell {
namespace {

struct alignas(8) SetVelocityArguments {
    Overlay::Vector3 velocity{};
    bool addToCurrent{};
    std::array<std::uint8_t, 3> padding{};
    std::uint32_t boneName{};
};

struct SetLocationArguments {
    Overlay::Vector3 destination{};
    bool sweep{};
    std::array<std::uint8_t, 7> padding{};
    std::array<std::uint8_t, 0xF8> hit{};
    bool teleport{true};
    bool result{};
};

static_assert(sizeof(SetVelocityArguments) == 0x20);
static_assert(offsetof(SetLocationArguments, sweep) == 0x18);
static_assert(offsetof(SetLocationArguments, teleport) == 0x118);
static_assert(offsetof(SetLocationArguments, result) == 0x119);
static_assert(sizeof(float) == 0x04);
constexpr float FlightAngularDamping = 100.0f;
constexpr std::uint8_t WorldStaticChannel = 0;
constexpr std::uint8_t IgnoreCollision = 0;
constexpr std::uint8_t BlockCollision = 2;

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }
bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }
std::uint64_t currentWorld(ProcessMemory& memory, std::uint64_t imageBase) {
    std::uint64_t engine{};
    std::uint64_t viewport{};
    std::uint64_t world{};
    return read(memory, imageBase + Offsets::GEngine, engine) && pointer(engine) && read(memory, engine + Offsets::GameViewport, viewport) && pointer(viewport) && read(memory, viewport + Offsets::ViewportWorld, world) && pointer(world) ? world : 0;
}
bool controlsVehicle(ProcessMemory& memory, const Agent::ReflectedCall& call) {
    std::uint64_t pawn{};
    std::uint64_t vehicle{};
    return read(memory, call.controller + Offsets::PlayerControllerAcknowledgedPawn, pawn) && pointer(pawn) && read(memory, pawn + Offsets::PlayerPawnCurrentVehicle, vehicle) && vehicle == call.guardObject;
}
void status(Agent::CallStatus value) { __atomic_store_n(&g_shellAgentStats.status, static_cast<std::int32_t>(value), __ATOMIC_RELEASE); }
std::uint64_t microseconds(std::chrono::steady_clock::time_point now) { return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count()); }
int flightMode(const MenuSettings& settings) {
    if (settings.nearbyChestInteractDebug || settings.vehicleInteractDebug || settings.cannonNoSweepTest) return 0;
    if (settings.vehicleFlyDebug) return settings.cannonIterativeTeleport ? 4 : 2;
    if (settings.cannonChestTeleport) return settings.cannonIterativeTeleport ? 3 : 1;
    return 0;
}

}

ShellVehicleFlight::ShellVehicleFlight() {
    running_.store(true);
    scanStarted_ = scePthreadCreate(&scanThread_, nullptr, scanEntry, this, "winship_flight_scan") == 0;
    flightStarted_ = scanStarted_ && scePthreadCreate(&flightThread_, nullptr, flightEntry, this, "winship_flight_ctl") == 0;
    if (!flightStarted_) {
        running_.store(false);
        if (scanStarted_) (void)scePthreadJoin(scanThread_, nullptr);
    }
}

ShellVehicleFlight::~ShellVehicleFlight() {
    running_.store(false);
    if (flightStarted_) (void)scePthreadJoin(flightThread_, nullptr);
    if (scanStarted_) (void)scePthreadJoin(scanThread_, nullptr);
    resetState();
}

void ShellVehicleFlight::configure(std::int32_t pid, std::uint64_t imageBase, const MenuSettings& settings) {
    const std::lock_guard<std::mutex> lock(configMutex_);
    pid_ = pid;
    imageBase_ = imageBase;
    settings_ = settings;
}

void ShellVehicleFlight::reset() {
    const std::lock_guard<std::mutex> lock(configMutex_);
    pid_ = 0;
    imageBase_ = 0;
    settings_.vehicleFlyDebug = false;
    settings_.cannonChestTeleport = false;
}

void ShellVehicleFlight::resetState() {
    shell_agent_clear_latest();
    nextStopPublish_ = {};
    chest_.reset();
    vehicle_.reset();
    state_ = {};
    nextCall_ = {};
    nextChest_ = {};
    nextCollisionRecovery_ = {};
    skipUntil_ = {};
    skipChest_ = 0;
    activeVehicle_ = 0;
    iterativeLocationFunction_ = 0;
    iterativeLocationFunctionIndex_ = 0;
    mode_ = 0;
    activePid_ = 0;
    scannedPreferredChest_.store(0);
    scannedSkipChest_.store(0);
    scannedSkipUntilMicroseconds_.store(0);
    const std::lock_guard<std::mutex> lock(targetMutex_);
    scannedChest_.reset();
    scannedVehicle_.reset();
    pendingRetiredChests_.clear();
    scanStatus_ = Agent::CallStatus::NoWorld;
}

void ShellVehicleFlight::retireChest(ProcessMemory& memory) {
    if (!chest_) return;
    Agent::RetiredChestCandidate retired{chest_->world, chest_->chest, chest_->chestClass, 0, chest_->chestLocation};
    (void)read(memory, chest_->chest + Offsets::ActorRootComponent, retired.root);
    const std::lock_guard<std::mutex> lock(targetMutex_);
    pendingRetiredChests_.push_back(retired);
    __atomic_add_fetch(&g_shellVehicleFlightStats.retiredQueued, 1, __ATOMIC_RELAXED);
    if (scannedChest_ && scannedChest_->chest == retired.actor) scannedChest_.reset();
}

void* ShellVehicleFlight::scanEntry(void* context) { static_cast<ShellVehicleFlight*>(context)->scanLoop(); return nullptr; }
void* ShellVehicleFlight::flightEntry(void* context) { static_cast<ShellVehicleFlight*>(context)->flightLoop(); return nullptr; }

void ShellVehicleFlight::scanLoop() {
    std::size_t sampleOffset{};
    Agent::ChestCandidateCache chestCandidates;
    std::int32_t candidatePid{};
    const RemoteTargetOps ops = nativeRemoteTargetOps();
    while (running_.load()) {
        MenuSettings settings;
        std::int32_t pid{};
        std::uint64_t imageBase{};
        {
            const std::lock_guard<std::mutex> lock(configMutex_);
            settings = settings_;
            pid = pid_;
            imageBase = imageBase_;
        }
        const int mode = flightMode(settings);
        if (!pid || !imageBase || !mode) { chestCandidates.clear(); candidatePid = 0; sceKernelUsleep(100000); continue; }
        if (candidatePid != pid) { chestCandidates.clear(); candidatePid = pid; }
        const std::uint64_t scanStarted = microseconds(wallClockNow());
        Ps4debugProcessMemory memory(pid, ops.read);
        std::optional<Agent::CannonTarget> chest;
        std::optional<Agent::VehicleFlightContext> vehicle;
        Agent::CallStatus scanStatus{};
        if (mode == 2 || mode == 4) {
            chestCandidates.clear();
            const auto scan = Agent::scanVehicleFlightContext(memory, imageBase, mode == 4 && settings.cannonIgnoreStaticObstacles);
            vehicle = scan.context;
            scanStatus = scan.status;
        } else {
            std::vector<Agent::RetiredChestCandidate> retired;
            {
                const std::lock_guard<std::mutex> lock(targetMutex_);
                retired.swap(pendingRetiredChests_);
            }
            for (const auto& chest : retired) { chestCandidates.retire(chest); __atomic_add_fetch(&g_shellVehicleFlightStats.retiredApplied, 1, __ATOMIC_RELAXED); }
            const std::uint64_t now = microseconds(wallClockNow());
            const std::uint64_t excluded = now < scannedSkipUntilMicroseconds_.load() ? scannedSkipChest_.load() : 0;
            const auto scan = Agent::scanCannonTarget(memory, imageBase, excluded, sampleOffset, settings.chestPlayerAvoidance ? static_cast<std::uint32_t>(std::clamp(settings.chestPlayerAvoidanceMeters, 0.0, 200.0)) : 0, settings.avoidRareChests, false, nullptr, scannedPreferredChest_.load(), true, settings.cannonIgnoreStaticObstacles, &chestCandidates);
            sampleOffset += 977;
            chest = scan.target;
            scanStatus = scan.status;
            __atomic_store_n(&g_shellVehicleFlightStats.retiredEntries, chestCandidates.retiredSize(), __ATOMIC_RELEASE);
            __atomic_store_n(&g_shellVehicleFlightStats.scanFailure, static_cast<std::int32_t>(scan.failure), __ATOMIC_RELEASE);
        }
        {
            const std::lock_guard<std::mutex> configLock(configMutex_);
            if (pid == pid_ && imageBase == imageBase_ && mode == flightMode(settings_)) {
                const std::lock_guard<std::mutex> targetLock(targetMutex_);
                scannedChest_ = chest;
                scannedVehicle_ = vehicle;
                scanStatus_ = scanStatus;
            }
        }
        __atomic_add_fetch(&g_shellVehicleFlightStats.scanLoops, 1, __ATOMIC_RELAXED);
        __atomic_store_n(&g_shellVehicleFlightStats.scanLastMicroseconds, microseconds(wallClockNow()) - scanStarted, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellVehicleFlightStats.scanStatus, static_cast<std::int32_t>(scanStatus), __ATOMIC_RELEASE);
        sceKernelUsleep(100000);
    }
}

bool ShellVehicleFlight::prepareDamping(ProcessMemory& memory, std::uint64_t component, std::uint64_t function, Agent::ReflectedBatch& batch) {
    std::uint32_t functionIndex{};
    float original{};
    if (!function || !read(memory, function + Offsets::ObjectInternalIndex, functionIndex) || !functionIndex) { status(Agent::CallStatus::PhysicsUnavailable); return false; }
    if (!dampingLease_) {
        if (!read(memory, component + Offsets::PrimitiveComponentBodyInstance + Offsets::BodyInstanceAngularDamping, original) || !std::isfinite(original) || original < 0.0f || original > 10000.0f) { status(Agent::CallStatus::PhysicsUnavailable); return false; }
    }
    Agent::ReflectedCall level = batch.calls[0];
    level.functionIndex = functionIndex;
    level.parameterSize = sizeof(float);
    std::memset(level.function, 0, sizeof(level.function));
    std::memcpy(level.function, "SetAngularDamping", sizeof("SetAngularDamping"));
    if (!dampingLease_) {
        DampingLease lease{};
        lease.restoreCall = level;
        lease.component = component;
        lease.original = original;
        std::memcpy(lease.restoreCall.parameters, &lease.original, sizeof(lease.original));
        dampingLease_ = lease;
    }
    float observed{};
    if (!read(memory, component + Offsets::PrimitiveComponentBodyInstance + Offsets::BodyInstanceAngularDamping, observed) || !std::isfinite(observed) || std::abs(observed - FlightAngularDamping) >= 0.01f) {
        std::memcpy(level.parameters, &FlightAngularDamping, sizeof(FlightAngularDamping));
        batch.calls[1] = batch.calls[0];
        batch.calls[0] = level;
        batch.count = 2;
    }
    return true;
}

bool ShellVehicleFlight::publishIterativeTeleport(ProcessMemory& memory, std::uint64_t imageBase, const Agent::ReflectedCall& stop, Overlay::Vector3 position, std::uint32_t speed, std::chrono::steady_clock::time_point now) {
    const bool chestMode = mode_ == 3;
    if (chestMode ? !chest_ : !vehicle_) { status(Agent::CallStatus::NoCannon); return false; }
    if (!iterativeLocationFunction_) {
        Agent::GameObjects objects(memory, imageBase);
        iterativeLocationFunction_ = objects.findFunction(0x6cb, "Actor", "K2_SetActorLocation", 0x11a);
        if (!iterativeLocationFunction_) iterativeLocationFunction_ = objects.findFunctionByName("Actor", "K2_SetActorLocation", 0x11a);
        if (!iterativeLocationFunction_ || !read(memory, iterativeLocationFunction_ + Offsets::ObjectInternalIndex, iterativeLocationFunctionIndex_) || !iterativeLocationFunctionIndex_) { status(Agent::CallStatus::WrongBuild); return false; }
    }
    const std::uint64_t vehicle = chestMode ? chest_->vehicle : vehicle_->vehicle;
    const std::uint64_t controller = chestMode ? chest_->controller : vehicle_->controller;
    Agent::ReflectedBatch stopBatch{};
    stopBatch.count = 1;
    stopBatch.calls[0] = stop;
    const bool levelCannon = Agent::WireVersion >= 7 && (chestMode ? chest_->cannonVehicle : vehicle_->cannonVehicle);
    const std::uint64_t angularDampingFunction = chestMode ? chest_->setAngularDampingFunction : vehicle_->setAngularDampingFunction;
    if (levelCannon && !prepareDamping(memory, stop.target, angularDampingFunction, stopBatch)) return false;
    if (stopBatch.count == 2 && now >= nextStopPublish_) {
        if (shell_agent_publish_latest_batch(&stopBatch, sizeof(stopBatch)) != 1) { status(Agent::CallStatus::CallFailed); return false; }
        nextStopPublish_ = now + std::chrono::seconds(1);
        return true;
    }
    if (now < nextCall_ || (chestMode && now < nextChest_)) return true;
    IterativeTeleportStep step{};
    CannonFlightState planned = state_;
    const std::uint64_t nowMicros = microseconds(now);
    if (chestMode) {
        if (!planIterativeTeleport(planned, chest_->chest, position, chest_->chestLocation, speed, nowMicros, step)) { status(Agent::CallStatus::InvalidTarget); return false; }
        const bool nearChest = Agent::distanceSquared(position, chest_->chestLocation) <= 300.0 * 300.0;
        if (nowMicros - planned.lastProgressMicroseconds > 5000000 || (nearChest && nowMicros - planned.lastProgressMicroseconds > 500000)) {
            if (nearChest) { retireChest(memory); __atomic_add_fetch(&g_shellVehicleFlightStats.nearTimeouts, 1, __ATOMIC_RELAXED); }
            skipChest_ = chest_->chest;
            skipUntil_ = now + std::chrono::seconds(20);
            scannedSkipChest_.store(skipChest_);
            scannedSkipUntilMicroseconds_.store(microseconds(skipUntil_));
            scannedPreferredChest_.store(0);
            chest_.reset();
            state_ = {};
            status(Agent::CallStatus::FlightStalled);
            return false;
        }
    } else {
        std::uint64_t camera{};
        Agent::Rotator view{};
        if (!read(memory, controller + Offsets::PlayerControllerCameraManager, camera) || !camera || !read(memory, camera + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov + Offsets::MinimalViewRotation, view) || !std::isfinite(view.pitch) || !std::isfinite(view.yaw) || std::abs(view.pitch) > 90.0) { status(Agent::CallStatus::InvalidTarget); return false; }
        const double pitch = view.pitch * 0.017453292519943295;
        const double yaw = view.yaw * 0.017453292519943295;
        const Overlay::Vector3 direction{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
        if (!planIterativeVehicleFly(planned, position, direction, speed, nowMicros, step)) { status(Agent::CallStatus::InvalidTarget); return false; }
    }
    if (step.arrived) { status(Agent::CallStatus::Flying); return true; }
    Agent::ReflectedCall move = stop;
    move.target = vehicle;
    move.functionIndex = iterativeLocationFunctionIndex_;
    move.parameterSize = 0x11a;
    std::memset(move.owner, 0, sizeof(move.owner));
    std::memset(move.function, 0, sizeof(move.function));
    std::memcpy(move.owner, "Actor", sizeof("Actor"));
    std::memcpy(move.function, "K2_SetActorLocation", sizeof("K2_SetActorLocation"));
    SetLocationArguments arguments{};
    arguments.destination = step.destination;
    arguments.sweep = false;
    std::memcpy(move.parameters, &arguments, move.parameterSize);
    Agent::ReflectedBatch batch{};
    batch.count = 2;
    batch.calls[0] = stop;
    batch.calls[1] = move;
    const int submitted = shell_agent_publish_once_batch(&batch, sizeof(batch));
    if (submitted == 1) {
        state_ = planned;
        __atomic_add_fetch(&g_shellVehicleFlightStats.submitted, 1, __ATOMIC_RELAXED);
        nextCall_ = nextIterativeTeleportDeadline(nextCall_, now);
        status(Agent::CallStatus::Flying);
    } else {
        status(Agent::CallStatus::CallFailed);
    }
    return submitted == 1;
}

void ShellVehicleFlight::flightLoop() {
    const RemoteTargetOps ops = nativeRemoteTargetOps();
    std::int32_t memoryPid{};
    std::unique_ptr<Ps4debugProcessMemory> memory;
    std::chrono::steady_clock::time_point missingSince{};
    while (running_.load()) {
        MenuSettings settings;
        std::int32_t pid{};
        std::uint64_t imageBase{};
        {
            const std::lock_guard<std::mutex> lock(configMutex_);
            settings = settings_;
            pid = pid_;
            imageBase = imageBase_;
        }
        if (!pid && memory && (collisionLease_ || dampingLease_)) {
            const auto now = wallClockNow();
            if (missingSince == std::chrono::steady_clock::time_point{}) missingSince = now;
            if (g_shellAgentStats.connected && restoreCollision(*memory)) restoreDamping(*memory);
            if ((collisionLease_ || dampingLease_) && now - missingSince < std::chrono::seconds(5)) { sceKernelUsleep(100000); continue; }
        } else if (pid) missingSince = {};
        if (pid != memoryPid) { if (memory && g_shellAgentStats.connected) releaseLeases(*memory); memory.reset(); memoryPid = pid; dampingLease_.reset(); collisionLease_.reset(); resetState(); }
        const std::uint64_t tickStarted = microseconds(wallClockNow());
        if (pid > 0 && imageBase) {
            if (!memory) memory.reset(new(std::nothrow) Ps4debugProcessMemory(pid, ops.read));
            if (memory) tick(*memory, imageBase, settings, wallClockNow());
        } else if (mode_) resetState();
        const std::uint64_t tickElapsed = microseconds(wallClockNow()) - tickStarted;
        __atomic_add_fetch(&g_shellVehicleFlightStats.flightLoops, 1, __ATOMIC_RELAXED);
        __atomic_store_n(&g_shellVehicleFlightStats.flightLastMicroseconds, tickElapsed, __ATOMIC_RELEASE);
        std::uint64_t peak = __atomic_load_n(&g_shellVehicleFlightStats.flightPeakMicroseconds, __ATOMIC_RELAXED);
        while (tickElapsed > peak && !__atomic_compare_exchange_n(&g_shellVehicleFlightStats.flightPeakMicroseconds, &peak, tickElapsed, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
        __atomic_store_n(&g_shellVehicleFlightStats.mode, mode_, __ATOMIC_RELEASE);
        __atomic_store_n(&g_shellVehicleFlightStats.pid, pid, __ATOMIC_RELEASE);
        sceKernelUsleep(1000);
    }
    if (memory && memoryPid > 0 && g_shellAgentStats.connected) releaseLeases(*memory);
}

void ShellVehicleFlight::releaseLeases(ProcessMemory& memory) {
    for (unsigned attempt = 0; attempt < 50 && g_shellAgentStats.connected && (collisionLease_ || dampingLease_); ++attempt) {
        if (restoreCollision(memory)) restoreDamping(memory);
        sceKernelUsleep(20000);
    }
}

bool ShellVehicleFlight::restoreDamping(ProcessMemory& memory) {
    if (!dampingLease_) return true;
    const std::uint64_t world = currentWorld(memory, dampingLease_->restoreCall.imageBase);
    if (world && world != dampingLease_->restoreCall.world) { dampingLease_.reset(); shell_agent_clear_latest(); return true; }
    if (!controlsVehicle(memory, dampingLease_->restoreCall)) {
        if (++dampingLease_->invalidChecks >= 3) { dampingLease_.reset(); shell_agent_clear_latest(); return true; }
        return false;
    }
    float current{};
    if (!read(memory, dampingLease_->component + Offsets::PrimitiveComponentBodyInstance + Offsets::BodyInstanceAngularDamping, current)) {
        if (++dampingLease_->invalidChecks >= 3) { dampingLease_.reset(); shell_agent_clear_latest(); return true; }
        return false;
    }
    dampingLease_->invalidChecks = 0;
    if (std::isfinite(current) && std::abs(current - dampingLease_->original) < 0.01f) { dampingLease_.reset(); shell_agent_clear_latest(); return true; }
    if (shell_agent_publish_latest(&dampingLease_->restoreCall, sizeof(dampingLease_->restoreCall)) < 0) status(Agent::CallStatus::Invalid);
    return false;
}

void ShellVehicleFlight::publishCollisionChange(ProcessMemory& memory, std::uint8_t response) {
    if (!collisionLease_ || !g_shellAgentStats.connected) { status(Agent::CallStatus::Disconnected); return; }
    std::uint64_t pawn{};
    if (!read(memory, collisionLease_->collisionCall.controller + Offsets::PlayerControllerAcknowledgedPawn, pawn) || !pointer(pawn)) { status(Agent::CallStatus::InvalidController); return; }
    Agent::ReflectedBatch batch{};
    batch.count = 2;
    batch.calls[0] = collisionLease_->pauseCall;
    batch.calls[1] = collisionLease_->collisionCall;
    batch.calls[0].pawn = pawn;
    batch.calls[1].pawn = pawn;
    batch.calls[1].parameters[1] = response;
    if (shell_agent_publish_latest_batch(&batch, sizeof(batch)) < 0) status(Agent::CallStatus::Invalid);
}

bool ShellVehicleFlight::restoreCollision(ProcessMemory& memory) {
    if (!collisionLease_) return true;
    const std::uint64_t world = currentWorld(memory, collisionLease_->collisionCall.imageBase);
    if (world && world != collisionLease_->collisionCall.world) { collisionLease_.reset(); shell_agent_clear_latest(); return true; }
    if (!controlsVehicle(memory, collisionLease_->collisionCall)) {
        if (++collisionLease_->invalidChecks >= 3) { collisionLease_.reset(); shell_agent_clear_latest(); return true; }
        return false;
    }
    std::uint64_t root{};
    if (!read(memory, collisionLease_->vehicle + Offsets::ActorRootComponent, root)) {
        if (++collisionLease_->invalidChecks >= 3) { collisionLease_.reset(); shell_agent_clear_latest(); return true; }
        return false;
    }
    if (root != collisionLease_->component) { collisionLease_.reset(); shell_agent_clear_latest(); return true; }
    std::uint8_t observed{};
    if (!read(memory, root + Offsets::PrimitiveComponentBodyInstance + Offsets::BodyInstanceWorldStaticResponse, observed)) {
        if (++collisionLease_->invalidChecks >= 3) { collisionLease_.reset(); shell_agent_clear_latest(); return true; }
        return false;
    }
    if (observed == collisionLease_->original) { collisionLease_.reset(); shell_agent_clear_latest(); return true; }
    collisionLease_->invalidChecks = 0;
    publishCollisionChange(memory, collisionLease_->original);
    return false;
}

void ShellVehicleFlight::recoverAbandonedCollision(ProcessMemory& memory, std::uint64_t imageBase) {
    const auto scan = Agent::scanVehicleFlightContext(memory, imageBase, true);
    if (!scan.context || !scan.context->cannonVehicle) return;
    const auto& context = *scan.context;
    std::uint8_t observed{};
    std::uint32_t functionIndex{};
    if (!read(memory, context.physicsComponent + Offsets::PrimitiveComponentBodyInstance + Offsets::BodyInstanceWorldStaticResponse, observed) || observed != IgnoreCollision || !read(memory, context.setVelocityFunction + Offsets::ObjectInternalIndex, functionIndex) || !functionIndex) return;
    Agent::ReflectedCall velocityCall{};
    velocityCall.imageBase = imageBase;
    velocityCall.world = context.world;
    velocityCall.controller = context.controller;
    velocityCall.pawn = context.pawn;
    velocityCall.target = context.physicsComponent;
    velocityCall.guardObject = context.vehicle;
    velocityCall.guardClass = context.vehicleClass;
    velocityCall.functionIndex = functionIndex;
    velocityCall.parameterSize = sizeof(SetVelocityArguments);
    std::memcpy(velocityCall.owner, "PrimitiveComponent", sizeof("PrimitiveComponent"));
    std::memcpy(velocityCall.function, "SetPhysicsLinearVelocity", sizeof("SetPhysicsLinearVelocity"));
    if (ensureCollisionIgnored(memory, context.vehicle, context.physicsComponent, context.setCollisionResponseFunction, velocityCall)) restoreCollision(memory);
}

bool ShellVehicleFlight::ensureCollisionIgnored(ProcessMemory& memory, std::uint64_t vehicle, std::uint64_t component, std::uint64_t function, const Agent::ReflectedCall& velocityCall) {
    std::uint8_t observed{};
    if (!read(memory, component + Offsets::PrimitiveComponentBodyInstance + Offsets::BodyInstanceWorldStaticResponse, observed)) { status(Agent::CallStatus::PhysicsUnavailable); return false; }
    if (!collisionLease_) {
        std::uint32_t functionIndex{};
        if ((observed != BlockCollision && observed != IgnoreCollision) || !function || !read(memory, function + Offsets::ObjectInternalIndex, functionIndex) || !functionIndex) { status(Agent::CallStatus::PhysicsUnavailable); return false; }
        CollisionLease lease{};
        lease.vehicle = vehicle;
        lease.component = component;
        lease.original = BlockCollision;
        lease.pauseCall = velocityCall;
        std::memset(lease.pauseCall.parameters, 0, sizeof(SetVelocityArguments));
        lease.collisionCall = velocityCall;
        lease.collisionCall.functionIndex = functionIndex;
        lease.collisionCall.parameterSize = 2;
        std::memset(lease.collisionCall.function, 0, sizeof(lease.collisionCall.function));
        std::memcpy(lease.collisionCall.function, "SetCollisionResponseToChannel", sizeof("SetCollisionResponseToChannel"));
        lease.collisionCall.parameters[0] = WorldStaticChannel;
        lease.collisionCall.parameters[1] = IgnoreCollision;
        collisionLease_ = lease;
    }
    if (observed == IgnoreCollision) return true;
    publishCollisionChange(memory, IgnoreCollision);
    return false;
}

void ShellVehicleFlight::tick(ProcessMemory& memory, std::uint64_t imageBase, const MenuSettings& settings, std::chrono::steady_clock::time_point now) {
    const int requestedMode = flightMode(settings);
    if (requestedMode != mode_) { resetState(); mode_ = requestedMode; }
    if (!mode_) {
        if (!collisionLease_ && settings.cannonIgnoreStaticObstacles && now >= nextCollisionRecovery_) { nextCollisionRecovery_ = now + std::chrono::seconds(5); recoverAbandonedCollision(memory, imageBase); }
        if (restoreCollision(memory)) restoreDamping(memory);
        return;
    }
    if (collisionLease_ && ((mode_ != 1 && mode_ != 3 && mode_ != 4) || !settings.cannonIgnoreStaticObstacles) && !restoreCollision(memory)) return;
    if (!g_shellAgentStats.connected) { status(Agent::CallStatus::Disconnected); return; }
    if ((mode_ == 1 || mode_ == 3) && chest_ && !Agent::farmableChest(memory, chest_->chest)) {
        shell_agent_clear_latest();
        if (!restoreCollision(memory)) return;
        if (Agent::consumedChest(memory, chest_->chest)) { retireChest(memory); __atomic_add_fetch(&g_shellVehicleFlightStats.consumedRetires, 1, __ATOMIC_RELAXED); }
        randomState_ ^= microseconds(now) + 0x9e3779b97f4a7c15ULL;
        randomState_ ^= randomState_ >> 12;
        randomState_ ^= randomState_ << 25;
        randomState_ ^= randomState_ >> 27;
        const std::uint64_t delay = Agent::packTeleportDelay(settings.teleportDelayFloorMs, settings.teleportDelayCeilingMs);
        nextChest_ = now + std::chrono::milliseconds(Agent::sampleTeleportDelay(delay, randomState_ * 0x2545f4914f6cdd1dULL));
        skipChest_ = chest_->chest;
        skipUntil_ = now + std::chrono::seconds(20);
        scannedSkipChest_.store(skipChest_);
        scannedSkipUntilMicroseconds_.store(microseconds(skipUntil_));
        scannedPreferredChest_.store(0);
        chest_.reset();
        state_ = {};
        status(Agent::CallStatus::Ok);
    }
    std::optional<Agent::CannonTarget> scannedChest;
    std::optional<Agent::VehicleFlightContext> scannedVehicle;
    Agent::CallStatus scanStatus{};
    {
        const std::lock_guard<std::mutex> lock(targetMutex_);
        scannedChest = scannedChest_;
        scannedVehicle = scannedVehicle_;
        scanStatus = scanStatus_;
    }
    if (mode_ == 1 || mode_ == 3) {
        if (scannedChest && scannedChest->chest == skipChest_ && now < skipUntil_) { scannedChest.reset(); scanStatus = Agent::CallStatus::NoChest; }
        const bool retain = chest_ && Agent::farmableChest(memory, chest_->chest) && !(settings.avoidRareChests && chest_->rareChest) && ((!scannedChest && (scanStatus == Agent::CallStatus::NoChest || scanStatus == Agent::CallStatus::NoWorld)) || (scannedChest && scannedChest->vehicle == chest_->vehicle && scannedChest->world == chest_->world && scannedChest->chest != chest_->chest));
        if (!retain) {
            if (!scannedChest) { if (!restoreCollision(memory)) return; shell_agent_clear_latest(); chest_.reset(); __atomic_add_fetch(&g_shellVehicleFlightStats.noTarget, 1, __ATOMIC_RELAXED); status(scanStatus); return; }
            if (!chest_ || chest_->chest != scannedChest->chest || chest_->vehicle != scannedChest->vehicle) state_ = {};
            chest_ = *scannedChest;
        }
        if (activeVehicle_ != chest_->vehicle) { activeVehicle_ = chest_->vehicle; state_ = {}; }
        scannedPreferredChest_.store(chest_->chest);
    } else {
        if (!scannedVehicle) { if (!restoreCollision(memory)) return; shell_agent_clear_latest(); vehicle_.reset(); __atomic_add_fetch(&g_shellVehicleFlightStats.noTarget, 1, __ATOMIC_RELAXED); status(scanStatus); return; }
        if (activeVehicle_ != scannedVehicle->vehicle) { activeVehicle_ = scannedVehicle->vehicle; state_ = {}; }
        vehicle_ = *scannedVehicle;
    }
    if ((mode_ == 1 || mode_ == 2) && (now < nextCall_ || now < nextChest_)) { __atomic_add_fetch(&g_shellVehicleFlightStats.cooldownWaits, 1, __ATOMIC_RELAXED); return; }
    const bool chestMode = mode_ == 1 || mode_ == 3;
    const std::uint64_t component = chestMode ? chest_->physicsComponent : vehicle_->physicsComponent;
    const std::uint64_t vehicle = chestMode ? chest_->vehicle : vehicle_->vehicle;
    const std::uint64_t function = chestMode ? chest_->setVelocityFunction : vehicle_->setVelocityFunction;
    const std::uint64_t angularDampingFunction = chestMode ? chest_->setAngularDampingFunction : vehicle_->setAngularDampingFunction;
    const bool levelCannon = Agent::WireVersion >= 7 && (chestMode ? chest_->cannonVehicle : vehicle_->cannonVehicle);
    const std::uint64_t world = chestMode ? chest_->world : vehicle_->world;
    const std::uint64_t controller = chestMode ? chest_->controller : vehicle_->controller;
    const std::uint64_t pawn = chestMode ? chest_->pawn : vehicle_->pawn;
    const std::uint64_t vehicleClass = chestMode ? chest_->vehicleClass : vehicle_->vehicleClass;
    std::uint32_t functionIndex{};
    std::uint64_t root{};
    Overlay::Vector3 position{};
    if (!read(memory, function + Offsets::ObjectInternalIndex, functionIndex) || !functionIndex || !read(memory, vehicle + Offsets::ActorRootComponent, root) || root != component || !read(memory, component + Offsets::SceneComponentRelativeLocation, position)) { status(Agent::CallStatus::PhysicsUnavailable); return; }
    if (collisionLease_ && collisionLease_->component != component && !restoreCollision(memory)) return;
    if (dampingLease_ && dampingLease_->component != component && !restoreDamping(memory)) return;
    Overlay::Vector3 velocity{};
    const std::uint32_t speed = static_cast<std::uint32_t>(std::clamp(std::lround(settings.cannonFlySpeedMetersPerSecond * 100.0), static_cast<long>(MinimumCannonFlightSpeedCentimetersPerSecond), static_cast<long>(MaximumCannonFlightSpeedCentimetersPerSecond)));
    Agent::ReflectedCall request{};
    request.imageBase = imageBase;
    request.world = world;
    request.controller = controller;
    request.pawn = pawn;
    request.target = component;
    request.guardObject = vehicle;
    request.guardClass = vehicleClass;
    request.functionIndex = functionIndex;
    request.parameterSize = sizeof(SetVelocityArguments);
    std::memcpy(request.owner, "PrimitiveComponent", sizeof("PrimitiveComponent"));
    std::memcpy(request.function, "SetPhysicsLinearVelocity", sizeof("SetPhysicsLinearVelocity"));
    if ((mode_ == 3 || mode_ == 4) && settings.cannonIgnoreStaticObstacles && levelCannon) {
        const bool ignore = mode_ == 4 || shouldIgnoreStaticObstacles(Agent::distanceSquared(position, chest_->chestLocation), collisionLease_.has_value());
        const std::uint64_t collisionFunction = mode_ == 3 ? chest_->setCollisionResponseFunction : vehicle_->setCollisionResponseFunction;
        if (ignore ? !ensureCollisionIgnored(memory, vehicle, component, collisionFunction, request) : !restoreCollision(memory)) return;
    }
    if (mode_ == 3 || mode_ == 4) { publishIterativeTeleport(memory, imageBase, request, position, speed, now); return; }
    if (mode_ == 1) {
        if (!planCannonFlight(state_, chest_->chest, position, chest_->chestLocation, speed, microseconds(now), velocity) || microseconds(now) - state_.lastProgressMicroseconds > 5000000) {
            if (!restoreCollision(memory)) return;
            skipChest_ = chest_->chest;
            skipUntil_ = now + std::chrono::seconds(20);
            scannedSkipChest_.store(skipChest_);
            scannedSkipUntilMicroseconds_.store(microseconds(skipUntil_));
            scannedPreferredChest_.store(0);
            chest_.reset();
            state_ = {};
            status(Agent::CallStatus::FlightStalled);
            return;
        }
    } else {
        std::uint64_t camera{};
        Agent::Rotator rotation{};
        if (!read(memory, controller + Offsets::PlayerControllerCameraManager, camera) || !camera || !read(memory, camera + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov + Offsets::MinimalViewRotation, rotation) || !std::isfinite(rotation.pitch) || !std::isfinite(rotation.yaw) || std::abs(rotation.pitch) > 90.0) { status(Agent::CallStatus::InvalidTarget); return; }
        const double pitch = rotation.pitch * 0.017453292519943295;
        const double yaw = rotation.yaw * 0.017453292519943295;
        const Overlay::Vector3 direction{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
        if (!planVehicleFly(state_, direction, speed, microseconds(now), velocity)) { status(Agent::CallStatus::CallFailed); return; }
        state_.lastPosition = position;
    }
    Agent::ReflectedBatch batch{};
    batch.count = 1;
    const SetVelocityArguments args{velocity, false, {}, 0};
    std::memcpy(request.parameters, &args, sizeof(args));
    batch.calls[0] = request;
    if (mode_ == 1 && settings.cannonIgnoreStaticObstacles && levelCannon) {
        const bool ignore = shouldIgnoreStaticObstacles(Agent::distanceSquared(position, chest_->chestLocation), collisionLease_.has_value());
        if (ignore ? !ensureCollisionIgnored(memory, vehicle, component, chest_->setCollisionResponseFunction, request) : !restoreCollision(memory)) return;
    }
    if (levelCannon) {
        if (!prepareDamping(memory, component, angularDampingFunction, batch)) return;
    } else if (dampingLease_ && !restoreDamping(memory)) {
        return;
    }
    const int submitted = shell_agent_publish_latest_batch(&batch, sizeof(batch));
    if (submitted == 1) { __atomic_add_fetch(&g_shellVehicleFlightStats.submitted, 1, __ATOMIC_RELAXED); nextCall_ = now + std::chrono::milliseconds(16); status(Agent::CallStatus::Flying); }
    else if (submitted == 0) __atomic_add_fetch(&g_shellVehicleFlightStats.queueBusy, 1, __ATOMIC_RELAXED);
}

}
