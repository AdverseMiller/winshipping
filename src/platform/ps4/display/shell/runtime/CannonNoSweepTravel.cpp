#include "platform/ps4/display/shell/runtime/CannonNoSweepTravel.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CannonScanner.hpp"
#include "platform/ps4/agent/ChestEligibility.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/display/shell/runtime/CannonNoSweepPlan.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"

#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::CannonNoSweepStats g_shellCannonNoSweepStats{};

namespace Winshipping::Ps4::Shell {
namespace {

constexpr std::uint64_t VehicleHealthSetOffset = 0x1780;
constexpr std::uint64_t HealthOffset = 0x54;
constexpr std::uint64_t LastDamagedTimeOffset = 0x10c0;
constexpr std::chrono::milliseconds ScanPeriod{400};
constexpr std::chrono::milliseconds StepPeriod{120};
constexpr std::chrono::milliseconds VerifyPeriod{100};
constexpr double MaximumPositionErrorCentimeters = 50.0;
constexpr unsigned MaximumSteps = 40;

struct SetVelocityArguments { Overlay::Vector3 velocity{}; std::uint8_t add{}; std::array<std::uint8_t, 3> padding{}; std::uint32_t boneName{}; };
struct SetLocationArguments { Overlay::Vector3 location{}; std::uint8_t sweep{}; std::array<std::uint8_t, 0xff> padding{}; std::uint8_t teleport{1}; std::array<std::uint8_t, 7> tail{}; };
static_assert(sizeof(SetVelocityArguments) == 0x20);
static_assert(sizeof(SetLocationArguments) == 0x120);
static_assert(offsetof(SetLocationArguments, teleport) == 0x118);

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }
bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }
bool finite(const Overlay::Vector3& value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) && std::abs(value.x) < 1e8 && std::abs(value.y) < 1e8 && std::abs(value.z) < 1e8; }

}

CannonNoSweepTravel::CannonNoSweepTravel() { threadStarted_ = scePthreadCreate(&thread_, nullptr, threadEntry, this, "winship_no_sweep") == 0; }

CannonNoSweepTravel::~CannonNoSweepTravel() {
    running_.store(false);
    if (threadStarted_) (void)scePthreadJoin(thread_, nullptr);
}

void CannonNoSweepTravel::configure(std::int32_t pid, std::uint64_t imageBase, bool enabled) {
    const std::lock_guard<std::mutex> lock(configMutex_);
    pid_ = pid;
    imageBase_ = imageBase;
    enabled_ = enabled;
}

void CannonNoSweepTravel::reset() { configure(0, 0, false); }

void CannonNoSweepTravel::clearCycle() {
    if (awaiting_) shell_agent_cancel_reflected();
    target_.reset();
    locationFunction_ = healthSet_ = 0;
    startingHealth_ = startingDamagedTime_ = 0.0f;
    phase_ = Phase::Idle;
    awaiting_ = false;
    moved_ = false;
    successfulSteps_ = 0;
}

void CannonNoSweepTravel::fail(CannonNoSweepStatus value) {
    if (value == CannonNoSweepStatus::Rejected) __atomic_add_fetch(&g_shellCannonNoSweepStats.rejected, 1, __ATOMIC_RELAXED);
    if (value == CannonNoSweepStatus::Snapback) __atomic_add_fetch(&g_shellCannonNoSweepStats.snapbacks, 1, __ATOMIC_RELAXED);
    if (value == CannonNoSweepStatus::Damaged) __atomic_add_fetch(&g_shellCannonNoSweepStats.damageEvents, 1, __ATOMIC_RELAXED);
    clearCycle();
    latched_ = true;
    status_.store(value);
}

void* CannonNoSweepTravel::threadEntry(void* context) { static_cast<CannonNoSweepTravel*>(context)->run(); return nullptr; }

void CannonNoSweepTravel::run() {
    const RemoteTargetOps ops = nativeRemoteTargetOps();
    std::int32_t activePid{};
    std::uint64_t activeBase{};
    std::unique_ptr<Ps4debugProcessMemory> memory;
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
        if (!enabled || pid != activePid || imageBase != activeBase) {
            clearCycle();
            latched_ = false;
            activePid = pid;
            activeBase = imageBase;
            memory.reset();
            status_.store(enabled ? CannonNoSweepStatus::WaitMatch : CannonNoSweepStatus::Off);
        }
        if (!enabled || !pid || !imageBase || latched_) { sceKernelUsleep(20000); continue; }
        if (!memory) memory.reset(new(std::nothrow) Ps4debugProcessMemory(pid, ops.read));
        if (!memory) { fail(CannonNoSweepStatus::ReadError); continue; }
        tick(*memory, imageBase, std::chrono::steady_clock::now());
        sceKernelUsleep(20000);
    }
    clearCycle();
}

bool CannonNoSweepTravel::readState(ProcessMemory& memory, Overlay::Vector3& position, float& health, float& lastDamagedTime) {
    if (!target_ || !healthSet_) return false;
    std::uint64_t vehicleRoot{};
    std::uint64_t currentVehicle{};
    std::uint64_t currentHealthSet{};
    if (!read(memory, target_->pawn + Offsets::PlayerPawnCurrentVehicle, currentVehicle) || currentVehicle != target_->vehicle || !read(memory, target_->vehicle + Offsets::ActorRootComponent, vehicleRoot) || vehicleRoot != target_->physicsComponent || !read(memory, target_->vehicle + VehicleHealthSetOffset, currentHealthSet) || currentHealthSet != healthSet_) return false;
    if (!read(memory, vehicleRoot + Offsets::SceneComponentRelativeLocation, position) || !read(memory, healthSet_ + HealthOffset, health) || !read(memory, target_->vehicle + LastDamagedTimeOffset, lastDamagedTime)) return false;
    return finite(position) && std::isfinite(health) && health > 0.0f && std::isfinite(lastDamagedTime);
}

bool CannonNoSweepTravel::acquireTarget(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now) {
    if (now < nextScan_) return false;
    nextScan_ = now + ScanPeriod;
    const auto scan = Agent::scanCannonTarget(memory, imageBase, 0, scanOffset_, 0, false, false, nullptr, 0, true);
    scanOffset_ += 977;
    if (!scan.target) {
        status_.store(scan.status == Agent::CallStatus::WrongBuild ? CannonNoSweepStatus::WrongBuild : scan.status == Agent::CallStatus::NoChest ? CannonNoSweepStatus::NoChest : scan.status == Agent::CallStatus::NoCannon ? CannonNoSweepStatus::PushCannon : CannonNoSweepStatus::WaitMatch);
        return false;
    }
    if (!scan.target->cannonVehicle) { status_.store(CannonNoSweepStatus::PushCannon); return false; }
    Agent::GameObjects objects(memory, imageBase);
    const std::uint64_t function = objects.findFunction(0x1a7c, "SceneComponent", "K2_SetWorldLocation", 0x119);
    if (!function) { fail(CannonNoSweepStatus::WrongBuild); return false; }
    std::uint64_t healthSet{};
    if (!read(memory, scan.target->vehicle + VehicleHealthSetOffset, healthSet) || !pointer(healthSet)) { fail(CannonNoSweepStatus::ReadError); return false; }
    target_ = scan.target;
    locationFunction_ = function;
    healthSet_ = healthSet;
    Overlay::Vector3 position{};
    if (!readState(memory, position, startingHealth_, startingDamagedTime_)) { fail(CannonNoSweepStatus::ReadError); return false; }
    __atomic_store_n(&g_shellCannonNoSweepStats.vehicle, target_->vehicle, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellCannonNoSweepStats.chest, target_->chest, __ATOMIC_RELEASE);
    g_shellCannonNoSweepStats.startingHealth = startingHealth_;
    g_shellCannonNoSweepStats.lastHealth = startingHealth_;
    status_.store(CannonNoSweepStatus::Moving);
    return true;
}

bool CannonNoSweepTravel::submit(ProcessMemory& memory, const char* owner, const char* function, std::uint64_t functionObject, std::uint32_t span, const void* arguments, std::size_t argumentBytes, Phase phase, std::chrono::steady_clock::time_point now) {
    if (!target_ || argumentBytes > Agent::MaximumReflectedParameters) return false;
    std::uint32_t functionIndex{};
    if (!read(memory, functionObject + Offsets::ObjectInternalIndex, functionIndex) || !functionIndex) return false;
    Agent::ReflectedCall call{};
    call.imageBase = target_->imageBase;
    call.world = target_->world;
    call.controller = target_->controller;
    call.pawn = target_->pawn;
    call.target = target_->physicsComponent;
    call.guardObject = target_->vehicle;
    call.guardClass = target_->vehicleClass;
    call.functionIndex = functionIndex;
    call.parameterSize = span;
    if (std::strlen(owner) >= sizeof(call.owner) || std::strlen(function) >= sizeof(call.function)) return false;
    std::memcpy(call.owner, owner, std::strlen(owner) + 1);
    std::memcpy(call.function, function, std::strlen(function) + 1);
    std::memcpy(call.parameters, arguments, argumentBytes);
    const int queued = shell_agent_submit_reflected(&call, sizeof(call));
    if (queued == 0) { __atomic_add_fetch(&g_shellCannonNoSweepStats.queueBusy, 1, __ATOMIC_RELAXED); status_.store(CannonNoSweepStatus::QueueBusy); return false; }
    if (queued != 1) { fail(CannonNoSweepStatus::Rejected); return false; }
    phase_ = phase;
    deadline_ = now + std::chrono::seconds(1);
    awaiting_ = true;
    status_.store(CannonNoSweepStatus::Moving);
    return true;
}

bool CannonNoSweepTravel::submitStop(ProcessMemory& memory, std::chrono::steady_clock::time_point now) {
    const SetVelocityArguments arguments{};
    return submit(memory, "PrimitiveComponent", "SetPhysicsLinearVelocity", target_->setVelocityFunction, sizeof(arguments), &arguments, sizeof(arguments), Phase::Stopping, now);
}

bool CannonNoSweepTravel::submitStep(ProcessMemory& memory, std::chrono::steady_clock::time_point now) {
    Overlay::Vector3 position{};
    float health{};
    float damagedTime{};
    if (!readState(memory, position, health, damagedTime)) { fail(CannonNoSweepStatus::ReadError); return false; }
    if (health < startingHealth_ - 0.5f || damagedTime > startingDamagedTime_ + 0.001f) { fail(CannonNoSweepStatus::Damaged); return false; }
    const auto step = planCannonNoSweepStep(position, target_->chestLocation);
    if (!step) { fail(CannonNoSweepStatus::ReadError); return false; }
    if (step->arrived) { clearCycle(); latched_ = true; status_.store(CannonNoSweepStatus::StopShort); return true; }
    requested_ = step->destination;
    SetLocationArguments arguments{};
    arguments.location = requested_;
    g_shellCannonNoSweepStats.lastRequestedX = requested_.x;
    g_shellCannonNoSweepStats.lastRequestedY = requested_.y;
    return submit(memory, "SceneComponent", "K2_SetWorldLocation", locationFunction_, 0x119, &arguments, 0x119, Phase::Moving, now);
}

void CannonNoSweepTravel::tick(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now) {
    if (!__atomic_load_n(&g_shellAgentStats.connected, __ATOMIC_ACQUIRE)) { status_.store(CannonNoSweepStatus::AgentOffline); return; }
    if (awaiting_) {
        Agent::ReflectedCall result{};
        int callStatus{};
        const int received = shell_agent_take_reflected_result(&result, sizeof(result), &callStatus);
        if (received == 0 && now < deadline_) return;
        awaiting_ = false;
        if (received != 1 || callStatus != static_cast<int>(Agent::CallStatus::Ok)) { fail(CannonNoSweepStatus::Rejected); return; }
        if (phase_ == Phase::Stopping) { submitStep(memory, now); return; }
        if (phase_ == Phase::Moving) { phase_ = Phase::Verify; verifyAt_ = now + VerifyPeriod; return; }
    }
    if (!target_) { acquireTarget(memory, imageBase, now); return; }
    if (phase_ == Phase::Verify) {
        if (now < verifyAt_) return;
        Overlay::Vector3 observed{};
        float health{};
        float damagedTime{};
        if (!readState(memory, observed, health, damagedTime)) { fail(CannonNoSweepStatus::ReadError); return; }
        g_shellCannonNoSweepStats.lastObservedX = observed.x;
        g_shellCannonNoSweepStats.lastObservedY = observed.y;
        g_shellCannonNoSweepStats.lastHealth = health;
        if (health < startingHealth_ - 0.5f || damagedTime > startingDamagedTime_ + 0.001f) { fail(CannonNoSweepStatus::Damaged); return; }
        if (std::hypot(observed.x - requested_.x, observed.y - requested_.y) > MaximumPositionErrorCentimeters) { fail(CannonNoSweepStatus::Snapback); return; }
        __atomic_add_fetch(&g_shellCannonNoSweepStats.steps, 1, __ATOMIC_RELAXED);
        moved_ = true;
        ++successfulSteps_;
        nextStep_ = now + StepPeriod;
        phase_ = Phase::Idle;
    }
    if (phase_ != Phase::Idle || now < nextStep_) return;
    if (!Agent::farmableChest(memory, target_->chest)) { fail(CannonNoSweepStatus::NoChest); return; }
    Overlay::Vector3 position{};
    float health{};
    float damagedTime{};
    if (!readState(memory, position, health, damagedTime)) { fail(CannonNoSweepStatus::ReadError); return; }
    if (moved_ && std::hypot(position.x - requested_.x, position.y - requested_.y) > MaximumPositionErrorCentimeters) { fail(CannonNoSweepStatus::Snapback); return; }
    if (health < startingHealth_ - 0.5f || damagedTime > startingDamagedTime_ + 0.001f) { fail(CannonNoSweepStatus::Damaged); return; }
    const auto plan = planCannonNoSweepStep(position, target_->chestLocation);
    if (!plan) { fail(CannonNoSweepStatus::ReadError); return; }
    if (plan->arrived) { clearCycle(); latched_ = true; status_.store(CannonNoSweepStatus::StopShort); return; }
    if (successfulSteps_ >= MaximumSteps) { fail(CannonNoSweepStatus::StepLimit); return; }
    submitStop(memory, now);
}

}
