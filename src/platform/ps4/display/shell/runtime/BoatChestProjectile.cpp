#include "platform/ps4/display/shell/runtime/BoatChestProjectile.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CannonScanner.hpp"
#include "platform/ps4/agent/ChestEligibility.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"
#include "platform/ps4/display/shell/runtime/BoatProjectileSearch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>

namespace Winshipping::Ps4::Shell {
namespace {

// Generated from the live 43.11 PS4 SDK; all array entries are checked against their runtime class before use.
constexpr std::uint64_t PredictedProjectilesOffset = 0x1670;
constexpr std::uint64_t ActorOwnerOffset = 0x158;
constexpr std::uint64_t ActorInstigatorOffset = 0x198;
constexpr std::chrono::milliseconds ScanPeriod{400};
constexpr std::chrono::milliseconds FirePeriod{650};

struct RemoteArray { std::uint64_t data{}; std::int32_t count{}; std::int32_t capacity{}; };
struct SetLocationArguments { Overlay::Vector3 location{}; std::uint8_t sweep{}; std::array<std::uint8_t, 0xff> padding{}; std::uint8_t teleport{1}; std::uint8_t result{}; };

static_assert(sizeof(RemoteArray) == 16);
static_assert(sizeof(SetLocationArguments) == 0x120);
static_assert(offsetof(SetLocationArguments, teleport) == 0x118);
static_assert(offsetof(SetLocationArguments, result) == 0x119);

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }
bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }
std::uint64_t pointerAt(ProcessMemory& memory, std::uint64_t address) { std::uint64_t value{}; return read(memory, address, value) && pointer(value) ? value : 0; }
bool finite(const Overlay::Vector3& value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) && std::abs(value.x) < 1e8 && std::abs(value.y) < 1e8 && std::abs(value.z) < 1e8; }

}

BoatChestProjectile::BoatChestProjectile() { threadStarted_ = scePthreadCreate(&thread_, nullptr, threadEntry, this, "winship_boat_projectile") == 0; }

BoatChestProjectile::~BoatChestProjectile() {
    running_.store(false);
    if (threadStarted_) (void)scePthreadJoin(thread_, nullptr);
}

void BoatChestProjectile::configure(std::int32_t pid, std::uint64_t imageBase, bool enabled) {
    const std::lock_guard<std::mutex> lock(configMutex_);
    pid_ = pid;
    imageBase_ = imageBase;
    enabled_ = enabled;
}

void BoatChestProjectile::reset() { configure(0, 0, false); }

void BoatChestProjectile::clearCycle() {
    if (awaiting_) shell_agent_cancel_reflected();
    target_.reset();
    weapon_ = projectile_ = projectileClass_ = 0;
    baselineProjectiles_.clear();
    baselineActors_.clear();
    phase_ = Phase::Idle;
    awaiting_ = false;
}

bool BoatChestProjectile::finishFireWhenDisabled(ProcessMemory& memory, std::chrono::steady_clock::time_point now) {
    if (!target_ || (phase_ != Phase::FireStart && phase_ != Phase::FireStop)) return true;
    if (awaiting_) {
        Agent::ReflectedCall result{};
        int callStatus{};
        const int received = shell_agent_take_reflected_result(&result, sizeof(result), &callStatus);
        if (received == 0 && now < deadline_) return false;
        awaiting_ = false;
        if (phase_ == Phase::FireStop) return true;
        phase_ = Phase::FireStop;
    }
    const std::uint8_t fireMode = 0;
    return !submit(memory, *target_, target_->pawn, "FortPawn", "PawnStopFire", stopFunction_, 1, &fireMode, sizeof(fireMode), Phase::FireStop, now);
}

void* BoatChestProjectile::threadEntry(void* context) { static_cast<BoatChestProjectile*>(context)->run(); return nullptr; }

void BoatChestProjectile::run() {
    const RemoteTargetOps ops = nativeRemoteTargetOps();
    std::int32_t memoryPid{};
    std::unique_ptr<Ps4debugProcessMemory> memory;
    bool wasEnabled{};
    while (running_.load()) {
        std::int32_t pid{};
        std::uint64_t imageBase{};
        bool enabled{};
        {
            const std::lock_guard<std::mutex> lock(configMutex_);
            pid = pid_;
            imageBase = imageBase_;
            enabled = enabled_;
        }
        if (pid != memoryPid) { clearCycle(); memory.reset(); memoryPid = pid; resolvedBase_ = 0; nextScan_ = nextFire_ = {}; }
        if (!pid || !imageBase || !enabled || !g_shellAgentStats.connected) {
            if (wasEnabled && !enabled && memory && g_shellAgentStats.connected && !finishFireWhenDisabled(*memory, std::chrono::steady_clock::now())) { sceKernelUsleep(20000); continue; }
            if (wasEnabled) clearCycle();
            status_.store(!enabled ? BoatProjectileStatus::Off : !pid || !imageBase ? BoatProjectileStatus::WaitMatch : BoatProjectileStatus::AgentOffline);
            wasEnabled = false;
            sceKernelUsleep(50000);
            continue;
        }
        wasEnabled = true;
        if (!memory) memory.reset(new(std::nothrow) Ps4debugProcessMemory(pid, ops.read));
        if (memory) tick(*memory, imageBase, std::chrono::steady_clock::now());
        sceKernelUsleep(20000);
    }
    clearCycle();
}

bool BoatChestProjectile::refreshTarget(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now) {
    if (now < nextScan_) return target_.has_value();
    nextScan_ = now + ScanPeriod;
    const auto scan = Agent::scanCannonTarget(memory, imageBase, 0, scanOffset_);
    scanOffset_ += 977;
    if (!scan.target) {
        target_.reset();
        status_.store(scan.status == Agent::CallStatus::NoCannon ? BoatProjectileStatus::EnterBoat : scan.status == Agent::CallStatus::NoChest ? BoatProjectileStatus::NoChest : scan.status == Agent::CallStatus::WrongBuild ? BoatProjectileStatus::WrongBuild : BoatProjectileStatus::WaitMatch);
        return false;
    }
    Agent::GameObjects objects(memory, imageBase);
    if (!objects.isA(scan.target->vehicle, "FortMeatballVehicle")) { target_.reset(); status_.store(BoatProjectileStatus::EnterBoat); return false; }
    const std::uint64_t weapon = pointerAt(memory, scan.target->pawn + Offsets::PawnCurrentWeapon);
    if (!weapon || !objects.isA(weapon, "FortWeaponRanged")) { target_.reset(); status_.store(BoatProjectileStatus::NoMissile); return false; }
    weapon_ = weapon;
    target_ = *scan.target;
    return true;
}

bool BoatChestProjectile::resolveFunctions(ProcessMemory& memory, std::uint64_t imageBase) {
    if (resolvedBase_ == imageBase && startFunction_ && stopFunction_ && locationFunction_) return true;
    Agent::GameObjects objects(memory, imageBase);
    if (!objects.valid()) return false;
    startFunction_ = objects.findFunction(0x899f, "FortPawn", "PawnStartFire", 1);
    stopFunction_ = objects.findFunction(0x89a1, "FortPawn", "PawnStopFire", 1);
    locationSpan_ = 0x11a;
    locationFunction_ = objects.findFunction(0x6cb, "Actor", "K2_SetActorLocation", locationSpan_);
    resolvedBase_ = imageBase;
    return startFunction_ && stopFunction_ && locationFunction_;
}

bool BoatChestProjectile::collectProjectiles(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t gameState, std::unordered_set<std::uint64_t>& output) {
    RemoteArray projectiles{};
    if (!read(memory, gameState + PredictedProjectilesOffset, projectiles) || projectiles.count < 0 || projectiles.count > 128 || projectiles.capacity < projectiles.count || projectiles.capacity > 256 || (projectiles.count && !pointer(projectiles.data))) return false;
    std::array<std::uint64_t, 128> entries{};
    if (projectiles.count && memory.read(projectiles.data, MutableBytes{reinterpret_cast<std::uint8_t*>(entries.data()), static_cast<std::size_t>(projectiles.count) * sizeof(entries[0])}) != 0) return false;
    Agent::GameObjects objects(memory, imageBase);
    for (int index = 0; index < projectiles.count; ++index) {
        if (pointer(entries[index]) && objects.isA(entries[index], "FortProjectileBase")) output.insert(entries[index]);
    }
    return true;
}

std::uint64_t BoatChestProjectile::newOwnedProjectile(ProcessMemory& memory, const Agent::CannonTarget& target) {
    std::unordered_set<std::uint64_t> current;
    if (!collectProjectiles(memory, target.imageBase, target.gameState, current)) return 0;
    for (const std::uint64_t projectile : current) {
        if (baselineProjectiles_.count(projectile)) continue;
        const std::uint64_t owner = pointerAt(memory, projectile + ActorOwnerOffset);
        const std::uint64_t instigator = pointerAt(memory, projectile + ActorInstigatorOffset);
        if (instigator != target.pawn && owner != target.pawn && owner != target.vehicle && owner != weapon_) continue;
        return projectile;
    }
    return 0;
}

bool BoatChestProjectile::submit(ProcessMemory& memory, const Agent::CannonTarget& target, std::uint64_t object, const char* owner, const char* function, std::uint64_t functionObject, std::uint32_t span, const void* arguments, std::size_t argumentBytes, Phase next, std::chrono::steady_clock::time_point now) {
    std::uint32_t functionIndex{};
    if (!read(memory, functionObject + Offsets::ObjectInternalIndex, functionIndex) || !functionIndex || argumentBytes > Agent::MaximumReflectedParameters) return false;
    Agent::ReflectedCall call{};
    call.imageBase = target.imageBase;
    call.world = target.world;
    call.controller = target.controller;
    call.pawn = target.pawn;
    call.target = object;
    call.guardObject = target.chest;
    call.guardClass = target.chestClass;
    call.functionIndex = functionIndex;
    call.parameterSize = span;
    if (std::strlen(owner) >= sizeof(call.owner) || std::strlen(function) >= sizeof(call.function)) return false;
    std::memcpy(call.owner, owner, std::strlen(owner) + 1);
    std::memcpy(call.function, function, std::strlen(function) + 1);
    if (argumentBytes) std::memcpy(call.parameters, arguments, argumentBytes);
    if (shell_agent_submit_reflected(&call, sizeof(call)) != 1) return false;
    phase_ = next;
    phaseSince_ = now;
    deadline_ = now + std::chrono::seconds(1);
    awaiting_ = true;
    return true;
}

bool BoatChestProjectile::submitLocation(ProcessMemory& memory, const Agent::CannonTarget& target, bool sweep, std::chrono::steady_clock::time_point now) {
    SetLocationArguments arguments{};
    arguments.location = sweep ? endPoint_ : nearPoint_;
    arguments.sweep = sweep ? 1 : 0;
    return submit(memory, target, projectile_, "Actor", "K2_SetActorLocation", locationFunction_, locationSpan_, &arguments, sizeof(arguments), sweep ? Phase::MoveSweep : Phase::MoveNear, now);
}

void BoatChestProjectile::tick(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now) {
    if (awaiting_) {
        Agent::ReflectedCall result{};
        int callStatus{};
        const int received = shell_agent_take_reflected_result(&result, sizeof(result), &callStatus);
        if (received == 0 && now < deadline_) return;
        awaiting_ = false;
        if (received != 1 || callStatus != static_cast<int>(Agent::CallStatus::Ok) || (phase_ == Phase::MoveNear && !result.parameters[0x119])) {
            if (phase_ == Phase::FireStart) { phase_ = Phase::FireStop; phaseSince_ = now - std::chrono::milliseconds(20); return; }
            clearCycle();
            status_.store(BoatProjectileStatus::Unconfirmed);
            nextFire_ = now + FirePeriod;
            return;
        }
        phaseSince_ = now;
        if (phase_ == Phase::FireStart) phase_ = Phase::FireStop;
        else if (phase_ == Phase::FireStop) phase_ = Phase::WaitProjectile;
        else if (phase_ == Phase::MoveNear) phase_ = Phase::MoveSweep;
        else if (phase_ == Phase::MoveSweep) phase_ = Phase::Verify;
    }
    if (phase_ == Phase::Idle) {
        if (now < nextFire_ || !refreshTarget(memory, imageBase, now)) return;
        if (!resolveFunctions(memory, imageBase) || !collectProjectiles(memory, imageBase, target_->gameState, baselineProjectiles_) || !collectWorldActorPointers(memory, target_->world, baselineActors_)) { status_.store(BoatProjectileStatus::WrongBuild); nextFire_ = now + std::chrono::seconds(2); return; }
        const std::uint8_t fireMode = 0;
        if (submit(memory, *target_, target_->pawn, "FortPawn", "PawnStartFire", startFunction_, 1, &fireMode, sizeof(fireMode), Phase::FireStart, now)) status_.store(BoatProjectileStatus::Firing);
        return;
    }
    if (phase_ == Phase::FireStop) {
        if (now - phaseSince_ < std::chrono::milliseconds(20)) return;
        const std::uint8_t fireMode = 0;
        if (!submit(memory, *target_, target_->pawn, "FortPawn", "PawnStopFire", stopFunction_, 1, &fireMode, sizeof(fireMode), Phase::FireStop, now)) return;
        return;
    }
    if (!target_ || !Agent::farmableChest(memory, target_->chest)) { clearCycle(); status_.store(BoatProjectileStatus::ChestChanged); nextFire_ = now + FirePeriod; return; }
    if (phase_ == Phase::WaitProjectile) {
        projectile_ = newOwnedProjectile(memory, *target_);
        if (!projectile_ && now >= nextActorSearch_) { projectile_ = findNewOwnedBoatMissile(memory, imageBase, target_->world, baselineActors_, target_->pawn, target_->vehicle, weapon_); nextActorSearch_ = now + std::chrono::milliseconds(150); }
        if (!projectile_) { if (now - phaseSince_ > std::chrono::seconds(2)) { clearCycle(); status_.store(BoatProjectileStatus::NoMissile); nextFire_ = now + std::chrono::seconds(1); } return; }
        projectileClass_ = pointerAt(memory, projectile_ + Offsets::ObjectClass);
        const std::uint64_t root = pointerAt(memory, projectile_ + Offsets::ActorRootComponent);
        Overlay::Vector3 launch{};
        if (!projectileClass_ || !root || !read(memory, root + Offsets::SceneComponentRelativeLocation, launch) || !finite(launch)) { clearCycle(); status_.store(BoatProjectileStatus::NoMissile); return; }
        const double dx = target_->chestLocation.x - launch.x;
        const double dy = target_->chestLocation.y - launch.y;
        const double length = std::hypot(dx, dy);
        if (length < 1.0 || !std::isfinite(length)) { clearCycle(); status_.store(BoatProjectileStatus::Unconfirmed); return; }
        nearPoint_ = {target_->chestLocation.x - dx / length * 120.0, target_->chestLocation.y - dy / length * 120.0, target_->chestLocation.z + 35.0};
        endPoint_ = {target_->chestLocation.x + dx / length * 80.0, target_->chestLocation.y + dy / length * 80.0, target_->chestLocation.z + 35.0};
        if (!submitLocation(memory, *target_, false, now)) return;
        status_.store(BoatProjectileStatus::Moving);
        return;
    }
    if (phase_ == Phase::MoveSweep) { if (submitLocation(memory, *target_, true, now)) status_.store(BoatProjectileStatus::Moving); return; }
    if (phase_ == Phase::Verify && now - phaseSince_ > std::chrono::milliseconds(500)) { clearCycle(); status_.store(BoatProjectileStatus::Unconfirmed); nextFire_ = now + FirePeriod; }
}

}
