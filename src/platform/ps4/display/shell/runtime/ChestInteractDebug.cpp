#include "platform/ps4/display/shell/runtime/ChestInteractDebug.hpp"

#include "platform/ps4/ActorProbe.hpp"
#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>

namespace Winshipping::Ps4::Shell {
namespace {

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }

std::uint64_t pointerAt(ProcessMemory& memory, std::uint64_t address) {
    std::uint64_t value{};
    return read(memory, address, value) && pointer(value) ? value : 0;
}

struct StartArguments { std::uint64_t actor{}; std::uint8_t attempt{}; std::array<std::uint8_t, 7> padding{}; };
struct AttemptArguments { std::uint64_t actor{}; std::uint64_t component{}; std::uint8_t type{2}; std::array<std::uint8_t, 7> padding{}; std::uint64_t optional{}; std::uint8_t attempt{}; std::array<std::uint8_t, 3> tail{}; std::int32_t requestId{}; };
struct EndArguments { std::uint64_t actor{}; std::uint8_t completed{1}; std::uint8_t attempt{}; std::array<std::uint8_t, 6> padding{}; };
struct WeakObject { std::int32_t index{}; std::int32_t serial{}; };

static_assert(sizeof(StartArguments) == 0x10);
static_assert(sizeof(AttemptArguments) == 0x28);
static_assert(sizeof(EndArguments) == 0x10);

}

void ChestInteractDebug::reset() {
    phase_ = Phase::Search;
    imageBase_ = world_ = controller_ = pawn_ = interaction_ = chest_ = chestClass_ = chestRoot_ = 0;
    awaiting_ = false;
    cancelRequested_ = false;
    interactComponent_ = optionalData_ = 0;
    holdMilliseconds_ = 750;
    interactionAttempt_ = 0;
    simpleMode_ = false;
    outcome_ = Outcome::Pending;
}

bool ChestInteractDebug::selectInteractionChest(ProcessMemory& memory, std::uint64_t expectedChest) {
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
        if (!actor || (expectedChest && actor != expectedChest) || !objects.isA(actor, "BuildingContainer")) continue;
        const std::uint64_t actorClass = pointerAt(memory, actor + Offsets::ObjectClass);
        const std::uint64_t actorRoot = pointerAt(memory, actor + Offsets::ActorRootComponent);
        if (!actorClass || !actorRoot) continue;
        chest_ = actor;
        chestClass_ = actorClass;
        chestRoot_ = actorRoot;
        if (!chestReachable(memory)) { chest_ = chestClass_ = chestRoot_ = 0; continue; }
        const std::uint64_t component = objects.resolveWeakObject(componentWeak.index, componentWeak.serial);
        interactComponent_ = component && objects.isA(component, "PrimitiveComponent") ? component : 0;
        const std::uint64_t optional = pointerAt(memory, context + Offsets::InteractContextOptionalObjectData);
        optionalData_ = optional && objects.isA(optional, "Object") ? optional : 0;
        interactionAttempt_ = attempt;
        simpleMode_ = duration <= 0.0f;
        holdMilliseconds_ = simpleMode_ ? 0 : std::clamp(static_cast<std::uint32_t>(std::ceil(duration * 1000.0f + 100.0f)), 100u, 10000u);
        return true;
    }
    return false;
}

bool ChestInteractDebug::localContext(ProcessMemory& memory, const WorldProbe& world) {
    const std::uint64_t gameInstance = pointerAt(memory, world.world + Offsets::WorldOwningGameInstance);
    const std::uint64_t players = gameInstance ? pointerAt(memory, gameInstance + Offsets::GameInstanceLocalPlayers) : 0;
    const std::uint64_t localPlayer = players ? pointerAt(memory, players) : 0;
    const std::uint64_t controller = localPlayer ? pointerAt(memory, localPlayer + Offsets::LocalPlayerPlayerController) : 0;
    const std::uint64_t pawn = controller ? pointerAt(memory, controller + Offsets::PlayerControllerAcknowledgedPawn) : 0;
    const std::uint64_t interaction = controller ? pointerAt(memory, controller + Offsets::PlayerControllerInteractionComponent) : 0;
    std::uint64_t vehicle{};
    if (!controller || !pawn || !interaction || !read(memory, pawn + Offsets::PlayerPawnCurrentVehicle, vehicle) || vehicle) return false;
    if (phase_ != Phase::Search && (controller != controller_ || pawn != pawn_ || interaction != interaction_)) return false;
    controller_ = controller;
    pawn_ = pawn;
    interaction_ = interaction;
    return true;
}

bool ChestInteractDebug::chestReachable(ProcessMemory& memory) const {
    if (!pawn_ || !chest_ || !chestRoot_) return false;
    const std::uint64_t pawnRoot = pointerAt(memory, pawn_ + Offsets::ActorRootComponent);
    std::uint64_t currentChestClass{};
    std::uint64_t currentChestRoot{};
    std::uint8_t searched{};
    std::uint8_t buried{};
    Overlay::Vector3 pawnPosition{};
    Overlay::Vector3 chestPosition{};
    if (!pawnRoot || !read(memory, chest_ + Offsets::ObjectClass, currentChestClass) || currentChestClass != chestClass_ || !read(memory, chest_ + Offsets::ActorRootComponent, currentChestRoot) || currentChestRoot != chestRoot_ || !read(memory, chest_ + Offsets::BuildingContainerSearchedFlags, searched) || (searched & Offsets::BuildingContainerSearchedMask) || !read(memory, chest_ + Offsets::BuildingContainerBuriedFlags, buried) || (buried & Offsets::BuildingContainerBuriedMask)) return false;
    if (!read(memory, pawnRoot + Offsets::SceneComponentRelativeLocation, pawnPosition) || !read(memory, chestRoot_ + Offsets::SceneComponentRelativeLocation, chestPosition)) return false;
    if (!std::isfinite(pawnPosition.x) || !std::isfinite(pawnPosition.y) || !std::isfinite(pawnPosition.z) || !std::isfinite(chestPosition.x) || !std::isfinite(chestPosition.y) || !std::isfinite(chestPosition.z)) return false;
    const double x = pawnPosition.x - chestPosition.x;
    const double y = pawnPosition.y - chestPosition.y;
    const double z = pawnPosition.z - chestPosition.z;
    return x * x + y * y + z * z <= 200.0 * 200.0;
}

bool ChestInteractDebug::queue(std::uint32_t index, const char* name, std::uint32_t span, const void* parameters, std::size_t size, std::chrono::steady_clock::time_point now) {
    Agent::ReflectedCall call{};
    call.imageBase = imageBase_;
    call.world = world_;
    call.controller = controller_;
    call.pawn = pawn_;
    call.target = interaction_;
    call.guardObject = chest_;
    call.guardClass = chestClass_;
    call.guardDistanceCentimeters = phase_ == Phase::End || phase_ == Phase::Cancel ? 0 : 200;
    call.functionIndex = index;
    call.parameterSize = span;
    std::memcpy(call.owner, "FortControllerComponent_Interaction", sizeof("FortControllerComponent_Interaction"));
    if (std::strlen(name) >= sizeof(call.function) || size > sizeof(call.parameters)) return false;
    std::memcpy(call.function, name, std::strlen(name) + 1);
    std::memcpy(call.parameters, parameters, size);
    if (shell_agent_submit_reflected(&call, sizeof(call)) != 1) return false;
    awaiting_ = true;
    requestDeadline_ = now + std::chrono::seconds(1);
    return true;
}

void ChestInteractDebug::tick(ProcessMemory& memory, std::uint64_t imageBase, const WorldProbe& world, const ActorProbeResult* actors, bool enabled, std::chrono::steady_clock::time_point now, std::uint64_t expectedChest) {
    const auto finish = [&](bool completed) {
        std::uint8_t searched{};
        const bool opened = completed && chest_ && read(memory, chest_ + Offsets::BuildingContainerSearchedFlags, searched) && (searched & Offsets::BuildingContainerSearchedMask);
        reset();
        outcome_ = opened ? Outcome::Opened : Outcome::Failed;
        nextSearch_ = now + std::chrono::milliseconds(opened ? 250 : 2000);
    };
    if (!enabled) {
        if (phase_ == Phase::Search || ((phase_ == Phase::Start || phase_ == Phase::Simple) && !awaiting_)) { reset(); return; }
        cancelRequested_ = true;
    }
    if (awaiting_) {
        Agent::ReflectedCall result{};
        int callStatus{};
        const int received = shell_agent_take_reflected_result(&result, sizeof(result), &callStatus);
        if (received == 0 && now < requestDeadline_) return;
        awaiting_ = false;
        if (received != 1 || callStatus != static_cast<int>(Agent::CallStatus::Ok)) { finish(false); return; }
        if (phase_ == Phase::Start) { phase_ = Phase::Hold; holdUntil_ = now + std::chrono::milliseconds(holdMilliseconds_); }
        else if (phase_ == Phase::Attempt) {
            if (simpleMode_) { finish(true); return; }
            phase_ = Phase::End;
        }
        else if (phase_ == Phase::End || phase_ == Phase::Cancel) { finish(phase_ == Phase::End); return; }
    }
    if (cancelRequested_) phase_ = Phase::Cancel;
    if (phase_ == Phase::Search) {
        if (now < nextSearch_) return;
        nextSearch_ = now + std::chrono::milliseconds(500);
        imageBase_ = imageBase;
        world_ = world.world;
        if (!localContext(memory, world)) return;
        if (!selectInteractionChest(memory, expectedChest) && actors && !actors->arrayDrifted) {
            const std::uint64_t pawnRoot = pointerAt(memory, pawn_ + Offsets::ActorRootComponent);
            Overlay::Vector3 pawnPosition{};
            if (!pawnRoot || !read(memory, pawnRoot + Offsets::SceneComponentRelativeLocation, pawnPosition)) return;
            double bestDistance = std::numeric_limits<double>::infinity();
            for (const auto& actor : actors->actors) {
                if (actor.kind != ActorKind::Chest || (expectedChest && actor.actor != expectedChest) || actor.searched || actor.buried || !actor.unattached || !actor.relativePosition || !actor.root) continue;
                const double x = pawnPosition.x - actor.relativePosition->x;
                const double y = pawnPosition.y - actor.relativePosition->y;
                const double z = pawnPosition.z - actor.relativePosition->z;
                const double distance = x * x + y * y + z * z;
                if (distance < bestDistance && distance <= 200.0 * 200.0) { bestDistance = distance; chest_ = actor.actor; chestClass_ = actor.type; chestRoot_ = actor.root; }
            }
        }
        if (!chest_) return;
        phase_ = simpleMode_ ? Phase::Simple : Phase::Start;
    }
    if (imageBase_ != imageBase || world_ != world.world || (expectedChest && chest_ != expectedChest) || !localContext(memory, world)) { reset(); return; }
    if (phase_ != Phase::End && phase_ != Phase::Cancel && !chestReachable(memory)) {
        if (phase_ == Phase::Start || phase_ == Phase::Simple) { reset(); return; }
        phase_ = Phase::Cancel;
    }
    if (phase_ == Phase::Start) { StartArguments args{chest_}; args.attempt = interactionAttempt_; (void)queue(0xACC0, "ServerNotifyStartLongUse", 0x9, &args, sizeof(args), now); }
    else if (phase_ == Phase::Simple || (phase_ == Phase::Hold && now >= holdUntil_)) { AttemptArguments args{}; args.actor = chest_; args.component = interactComponent_; args.type = simpleMode_ ? 1 : 2; args.optional = optionalData_; args.attempt = interactionAttempt_; args.requestId = static_cast<std::int32_t>(++requestId_); if (queue(0xACBE, "ServerAttemptInteract", sizeof(args), &args, sizeof(args), now)) phase_ = Phase::Attempt; }
    else if (phase_ == Phase::End) { EndArguments args{chest_}; args.attempt = interactionAttempt_; (void)queue(0xACBF, "ServerNotifyEndLongUse", 0xa, &args, sizeof(args), now); }
    else if (phase_ == Phase::Cancel) { EndArguments args{chest_}; args.completed = 0; args.attempt = interactionAttempt_; (void)queue(0xACBF, "ServerNotifyEndLongUse", 0xa, &args, sizeof(args), now); }
}

}
