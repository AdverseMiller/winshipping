#include "platform/ps4/display/shell/runtime/VehicleInteractDebug.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace Winshipping::Ps4::Shell {
namespace {

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }

std::uint64_t pointerAt(ProcessMemory& memory, std::uint64_t address) {
    std::uint64_t value{};
    return read(memory, address, value) && pointer(value) ? value : 0;
}

bool vehicleClass(Agent::GameObjects& objects, std::uint64_t actor) { return objects.isA(actor, "FortAthenaVehicle") || objects.isA(actor, "FortMountedTurret"); }

struct WeakObject { std::int32_t index{}; std::int32_t serial{}; };
struct StartArguments { std::uint64_t actor{}; std::uint8_t attempt{}; std::array<std::uint8_t, 7> padding{}; };
struct AttemptArguments { std::uint64_t actor{}; std::uint64_t component{}; std::uint8_t type{1}; std::array<std::uint8_t, 7> padding{}; std::uint64_t optional{}; std::uint8_t attempt{}; std::array<std::uint8_t, 3> tail{}; std::int32_t requestId{}; };
struct EndArguments { std::uint64_t actor{}; std::uint8_t completed{1}; std::uint8_t attempt{}; std::array<std::uint8_t, 6> padding{}; };

static_assert(sizeof(StartArguments) == 0x10);
static_assert(sizeof(AttemptArguments) == 0x28);
static_assert(sizeof(EndArguments) == 0x10);

}

void VehicleInteractDebug::reset() {
    phase_ = Phase::Search;
    imageBase_ = world_ = controller_ = pawn_ = interaction_ = vehicle_ = vehicleClass_ = vehicleRoot_ = 0;
    interactComponent_ = optionalData_ = 0;
    holdMilliseconds_ = 0;
    interactionAttempt_ = 0;
    awaiting_ = false;
    cancelRequested_ = false;
    outcome_ = Outcome::Pending;
}

bool VehicleInteractDebug::localContext(ProcessMemory& memory, const WorldProbe& world, std::uint64_t& currentVehicle) {
    const std::uint64_t gameInstance = pointerAt(memory, world.world + Offsets::WorldOwningGameInstance);
    const std::uint64_t players = gameInstance ? pointerAt(memory, gameInstance + Offsets::GameInstanceLocalPlayers) : 0;
    const std::uint64_t localPlayer = players ? pointerAt(memory, players) : 0;
    const std::uint64_t controller = localPlayer ? pointerAt(memory, localPlayer + Offsets::LocalPlayerPlayerController) : 0;
    const std::uint64_t pawn = controller ? pointerAt(memory, controller + Offsets::PlayerControllerAcknowledgedPawn) : 0;
    const std::uint64_t interaction = controller ? pointerAt(memory, controller + Offsets::PlayerControllerInteractionComponent) : 0;
    if (!controller || !pawn || !interaction || !read(memory, pawn + Offsets::PlayerPawnCurrentVehicle, currentVehicle)) return false;
    if (phase_ != Phase::Search && (controller != controller_ || pawn != pawn_ || interaction != interaction_)) return false;
    controller_ = controller;
    pawn_ = pawn;
    interaction_ = interaction;
    return true;
}

bool VehicleInteractDebug::vehicleReachable(ProcessMemory& memory) const {
    if (!pawn_ || !vehicle_ || !vehicleRoot_ || !vehicleClass_) return false;
    const std::uint64_t pawnRoot = pointerAt(memory, pawn_ + Offsets::ActorRootComponent);
    if (!pawnRoot || pointerAt(memory, vehicle_ + Offsets::ObjectClass) != vehicleClass_ || pointerAt(memory, vehicle_ + Offsets::ActorRootComponent) != vehicleRoot_) return false;
    Overlay::Vector3 pawnPosition{};
    Overlay::Vector3 vehiclePosition{};
    if (!read(memory, pawnRoot + Offsets::SceneComponentRelativeLocation, pawnPosition) || !read(memory, vehicleRoot_ + Offsets::SceneComponentRelativeLocation, vehiclePosition)) return false;
    if (!std::isfinite(pawnPosition.x) || !std::isfinite(pawnPosition.y) || !std::isfinite(pawnPosition.z) || !std::isfinite(vehiclePosition.x) || !std::isfinite(vehiclePosition.y) || !std::isfinite(vehiclePosition.z)) return false;
    const double x = pawnPosition.x - vehiclePosition.x;
    const double y = pawnPosition.y - vehiclePosition.y;
    const double z = pawnPosition.z - vehiclePosition.z;
    return x * x + y * y + z * z <= 350.0 * 350.0;
}

bool VehicleInteractDebug::selectContextVehicle(ProcessMemory& memory, std::uint64_t expectedVehicle) {
    Agent::GameObjects objects(memory, imageBase_);
    if (!objects.valid()) return false;
    const std::array<std::uint64_t, 2> contexts{pointerAt(memory, interaction_ + Offsets::InteractionResponse), pointerAt(memory, interaction_ + Offsets::PossibleInteractContextInfo)};
    for (const std::uint64_t context : contexts) {
        if (!context) continue;
        WeakObject actorWeak{};
        WeakObject componentWeak{};
        float duration{};
        std::uint8_t attempt{};
        if (!read(memory, context + Offsets::InteractContextReceivingActor, actorWeak) || !read(memory, context + Offsets::InteractContextComponent, componentWeak) || !read(memory, context + Offsets::InteractContextRequiredDuration, duration) || !read(memory, context + Offsets::InteractContextAttempted, attempt) || !std::isfinite(duration) || duration < 0.0f || duration > 10.0f || attempt > 2) continue;
        const std::uint64_t actor = objects.resolveWeakObject(actorWeak.index, actorWeak.serial);
        if (!actor || (expectedVehicle && actor != expectedVehicle) || !vehicleClass(objects, actor)) continue;
        vehicle_ = actor;
        vehicleClass_ = pointerAt(memory, actor + Offsets::ObjectClass);
        vehicleRoot_ = pointerAt(memory, actor + Offsets::ActorRootComponent);
        if (!vehicleReachable(memory)) { vehicle_ = vehicleClass_ = vehicleRoot_ = 0; continue; }
        const std::uint64_t component = objects.resolveWeakObject(componentWeak.index, componentWeak.serial);
        interactComponent_ = component && objects.isA(component, "PrimitiveComponent") ? component : 0;
        const std::uint64_t optional = pointerAt(memory, context + Offsets::InteractContextOptionalObjectData);
        optionalData_ = optional && objects.isA(optional, "Object") ? optional : 0;
        holdMilliseconds_ = duration > 0.0f ? std::clamp(static_cast<std::uint32_t>(std::ceil(duration * 1000.0f + 100.0f)), 100u, 10000u) : 0;
        interactionAttempt_ = attempt;
        return true;
    }
    return false;
}

bool VehicleInteractDebug::selectCachedVehicle(ProcessMemory& memory, const ActorProbeResult* actors, std::uint64_t expectedVehicle) {
    if (!actors || actors->arrayDrifted) return false;
    const std::uint64_t pawnRoot = pointerAt(memory, pawn_ + Offsets::ActorRootComponent);
    Overlay::Vector3 pawnPosition{};
    if (!pawnRoot || !read(memory, pawnRoot + Offsets::SceneComponentRelativeLocation, pawnPosition)) return false;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (const auto& actor : actors->actors) {
        if (actor.kind != ActorKind::Vehicle || (expectedVehicle && actor.actor != expectedVehicle) || actor.occupied || !actor.unattached || !actor.relativePosition || !actor.root) continue;
        const double x = pawnPosition.x - actor.relativePosition->x;
        const double y = pawnPosition.y - actor.relativePosition->y;
        const double z = pawnPosition.z - actor.relativePosition->z;
        const double distance = x * x + y * y + z * z;
        if (distance < bestDistance && distance <= 350.0 * 350.0) { bestDistance = distance; vehicle_ = actor.actor; vehicleClass_ = actor.type; vehicleRoot_ = actor.root; }
    }
    return vehicle_ && vehicleReachable(memory);
}

bool VehicleInteractDebug::queue(ProcessMemory& memory, std::uint32_t index, const char* owner, const char* name, std::uint32_t span, const void* parameters, std::size_t size, bool exiting, std::chrono::steady_clock::time_point now) {
    Agent::ReflectedCall call{};
    call.imageBase = imageBase_;
    call.world = world_;
    call.controller = controller_;
    call.pawn = pawn_;
    call.target = exiting ? controller_ : interaction_;
    call.guardObject = vehicle_;
    call.guardClass = vehicleClass_;
    call.guardDistanceCentimeters = exiting || phase_ == Phase::Cancel ? 0 : 350;
    call.functionIndex = index;
    call.parameterSize = span;
    if (std::strlen(owner) >= sizeof(call.owner) || std::strlen(name) >= sizeof(call.function) || size > sizeof(call.parameters) || (size && !parameters)) return false;
    std::memcpy(call.owner, owner, std::strlen(owner) + 1);
    std::memcpy(call.function, name, std::strlen(name) + 1);
    if (size) std::memcpy(call.parameters, parameters, size);
    if (exiting && pointerAt(memory, pawn_ + Offsets::PlayerPawnCurrentVehicle) != vehicle_) return false;
    if (shell_agent_submit_reflected(&call, sizeof(call)) != 1) return false;
    awaiting_ = true;
    requestDeadline_ = now + std::chrono::seconds(1);
    return true;
}

void VehicleInteractDebug::tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const ActorProbeResult* actors, bool enabled, std::chrono::steady_clock::time_point now, Mode mode, std::uint64_t expectedVehicle) {
    if (mode != Mode::Cycle && outcome_ != Outcome::Pending) return;
    if (!enabled) {
        const bool needsCancel = holdMilliseconds_ && (phase_ == Phase::Hold || phase_ == Phase::Enter || phase_ == Phase::End || phase_ == Phase::Cancel || (phase_ == Phase::Start && awaiting_));
        if (awaiting_) {
            Agent::ReflectedCall result{};
            int status{};
            if (shell_agent_take_reflected_result(&result, sizeof(result), &status) == 0 && now < requestDeadline_) return;
            awaiting_ = false;
            if (phase_ == Phase::Cancel) { reset(); return; }
        }
        if (!needsCancel) { reset(); return; }
        cancelRequested_ = true;
    }
    if (awaiting_) {
        Agent::ReflectedCall result{};
        int callStatus{};
        const int received = shell_agent_take_reflected_result(&result, sizeof(result), &callStatus);
        if (received == 0 && now < requestDeadline_) return;
        awaiting_ = false;
        if (received != 1 || callStatus != static_cast<int>(Agent::CallStatus::Ok)) { reset(); outcome_ = Outcome::Failed; nextAction_ = now + std::chrono::seconds(1); return; }
        if (phase_ == Phase::Start) { phase_ = Phase::Hold; holdUntil_ = now + std::chrono::milliseconds(holdMilliseconds_); }
        else if (phase_ == Phase::Enter) {
            if (holdMilliseconds_) phase_ = Phase::End;
            else { phase_ = Phase::WaitEnter; transitionDeadline_ = now + std::chrono::seconds(2); }
        }
        else if (phase_ == Phase::End) { phase_ = Phase::WaitEnter; transitionDeadline_ = now + std::chrono::seconds(2); }
        else if (phase_ == Phase::Exit) { phase_ = Phase::WaitExit; transitionDeadline_ = now + std::chrono::seconds(2); }
        else if (phase_ == Phase::Cancel) { reset(); return; }
    }
    if (imageBase_ && (imageBase_ != imageBase || world_ != world.world)) { reset(); return; }
    imageBase_ = imageBase;
    world_ = world.world;
    std::uint64_t currentVehicle{};
    if (!localContext(memory, world, currentVehicle)) { reset(); return; }
    if (cancelRequested_) phase_ = Phase::Cancel;
    if (phase_ == Phase::Search) {
        if (now < nextAction_) return;
        if (currentVehicle && mode != Mode::Enter && (!expectedVehicle || currentVehicle == expectedVehicle)) {
            vehicle_ = currentVehicle;
            vehicleClass_ = pointerAt(memory, vehicle_ + Offsets::ObjectClass);
            vehicleRoot_ = pointerAt(memory, vehicle_ + Offsets::ActorRootComponent);
            if (!vehicleClass_ || !vehicleRoot_) { reset(); return; }
            phase_ = Phase::Exit;
        } else if (!currentVehicle && mode != Mode::Exit) {
            if (!vehicleReachable(memory) && !selectContextVehicle(memory, expectedVehicle) && !selectCachedVehicle(memory, actors, expectedVehicle)) { nextAction_ = now + std::chrono::milliseconds(200); return; }
            phase_ = holdMilliseconds_ ? Phase::Start : Phase::Enter;
        } else { reset(); outcome_ = Outcome::Failed; return; }
    }
    if (phase_ == Phase::WaitEnter) {
        if (currentVehicle && (!expectedVehicle || currentVehicle == expectedVehicle)) {
            if (mode == Mode::Enter) { reset(); outcome_ = Outcome::Completed; return; }
            vehicle_ = currentVehicle;
            vehicleClass_ = pointerAt(memory, vehicle_ + Offsets::ObjectClass);
            vehicleRoot_ = pointerAt(memory, vehicle_ + Offsets::ActorRootComponent);
            if (!vehicleClass_ || !vehicleRoot_) { reset(); return; }
            phase_ = Phase::Exit;
            nextAction_ = now + std::chrono::milliseconds(500);
        } else if (now >= transitionDeadline_ || currentVehicle) { reset(); outcome_ = Outcome::Failed; nextAction_ = now + std::chrono::seconds(1); }
        return;
    }
    if (phase_ == Phase::WaitExit) {
        if (!currentVehicle) { if (mode == Mode::Exit) { reset(); outcome_ = Outcome::Completed; } else { phase_ = Phase::Search; nextAction_ = now + std::chrono::milliseconds(500); } }
        else if (now >= transitionDeadline_) { reset(); outcome_ = Outcome::Failed; nextAction_ = now + std::chrono::seconds(1); }
        return;
    }
    if (phase_ == Phase::Exit) {
        if (!currentVehicle) { phase_ = Phase::Search; nextAction_ = now + std::chrono::milliseconds(500); return; }
        if (now >= nextAction_ && currentVehicle == vehicle_) (void)queue(memory, 0x8EEB, "FortPlayerControllerZone", "ServerAttemptExitVehicle", 0, nullptr, 0, true, now);
        return;
    }
    if (phase_ == Phase::Cancel) { EndArguments args{vehicle_}; args.completed = 0; args.attempt = interactionAttempt_; (void)queue(memory, 0xACBF, "FortControllerComponent_Interaction", "ServerNotifyEndLongUse", 0xa, &args, sizeof(args), false, now); return; }
    if (phase_ == Phase::Start) { StartArguments args{vehicle_}; args.attempt = interactionAttempt_; (void)queue(memory, 0xACC0, "FortControllerComponent_Interaction", "ServerNotifyStartLongUse", 0x9, &args, sizeof(args), false, now); return; }
    if (phase_ == Phase::Hold && now < holdUntil_) return;
    if (phase_ == Phase::Hold) phase_ = Phase::Enter;
    if (phase_ == Phase::Enter) {
        if (currentVehicle || !vehicleReachable(memory)) { reset(); return; }
        AttemptArguments args{};
        args.actor = vehicle_;
        args.component = interactComponent_;
        args.type = holdMilliseconds_ ? 2 : 1;
        args.optional = optionalData_;
        args.attempt = interactionAttempt_;
        args.requestId = static_cast<std::int32_t>(++requestId_);
        (void)queue(memory, 0xACBE, "FortControllerComponent_Interaction", "ServerAttemptInteract", 0x28, &args, sizeof(args), false, now);
    } else if (phase_ == Phase::End) { EndArguments args{vehicle_}; args.attempt = interactionAttempt_; (void)queue(memory, 0xACBF, "FortControllerComponent_Interaction", "ServerNotifyEndLongUse", 0xa, &args, sizeof(args), false, now); }
}

}
