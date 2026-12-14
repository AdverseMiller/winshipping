#include "platform/ps4/agent/CannonScanner.hpp"

#include "platform/ps4/ActorProbe.hpp"
#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/agent/ChestEligibility.hpp"
#include "platform/ps4/agent/ChestSelection.hpp"
#include "platform/ps4/agent/PlayerAvoidance.hpp"

#include <cmath>
#include <limits>
#include <string>

namespace Winshipping::Ps4::Agent {
namespace {

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

bool pointer(std::uint64_t value) { return value >= 0x10000 && value <= 0x00007FFFFFFFFFFFULL && (value & 7) == 0; }

std::uint64_t pointerAt(ProcessMemory& memory, std::uint64_t address) {
    std::uint64_t value{};
    return read(memory, address, value) && pointer(value) ? value : 0;
}

bool localContext(ProcessMemory& memory, GameObjects& objects, const WorldProbe& world, std::uint64_t& controller, std::uint64_t& pawn, std::uint64_t& vehicle, Overlay::Vector3& pawnPosition) {
    const std::uint64_t gameInstance = pointerAt(memory, world.world + Offsets::WorldOwningGameInstance);
    const std::uint64_t players = gameInstance ? pointerAt(memory, gameInstance + Offsets::GameInstanceLocalPlayers) : 0;
    const std::uint64_t localPlayer = players ? pointerAt(memory, players) : 0;
    controller = localPlayer ? pointerAt(memory, localPlayer + Offsets::LocalPlayerPlayerController) : 0;
    pawn = controller ? pointerAt(memory, controller + Offsets::PlayerControllerAcknowledgedPawn) : 0;
    // CurrentVehicle also identifies a PushCannon while the character pushes it; no seat state is required.
    vehicle = pawn ? pointerAt(memory, pawn + Offsets::PlayerPawnCurrentVehicle) : 0;
    if (pawn && !vehicle && objects.isA(pawn, "FortCharacterVehicle")) vehicle = pawn;
    const std::uint64_t vehicleRoot = vehicle ? pointerAt(memory, vehicle + Offsets::ActorRootComponent) : 0;
    return controller && pawn && vehicle && vehicleRoot && read(memory, vehicleRoot + Offsets::SceneComponentRelativeLocation, pawnPosition) && std::isfinite(pawnPosition.x) && std::isfinite(pawnPosition.y) && std::isfinite(pawnPosition.z);
}

std::uint64_t resolveVelocityFunction(GameObjects& objects, std::uint64_t imageBase) {
    static unsigned failedScans{};
    (void)imageBase;
    if (const auto function = objects.findFunction(0x19CD, "PrimitiveComponent", "SetPhysicsLinearVelocity", 0x20)) return function;
    return failedScans++ % 20 == 0 ? objects.findFunctionByName("PrimitiveComponent", "SetPhysicsLinearVelocity", 0x20) : 0;
}

std::uint64_t resolveAngularDampingFunction(GameObjects& objects, std::uint64_t imageBase) {
    static unsigned failedScans{};
    (void)imageBase;
    if (const auto function = objects.findFunction(0x199A, "PrimitiveComponent", "SetAngularDamping", 0x04)) return function;
    return failedScans++ % 20 == 0 ? objects.findFunctionByName("PrimitiveComponent", "SetAngularDamping", 0x04) : 0;
}

std::uint64_t resolveCollisionResponseFunction(GameObjects& objects, std::uint64_t imageBase) {
    static unsigned failedScans{};
    (void)imageBase;
    if (const auto function = objects.findFunction(0x19A6, "PrimitiveComponent", "SetCollisionResponseToChannel", 0x02)) return function;
    return failedScans++ % 20 == 0 ? objects.findFunctionByName("PrimitiveComponent", "SetCollisionResponseToChannel", 0x02) : 0;
}

bool cannonVehicle(GameObjects& objects, std::uint64_t vehicle) { return objects.isA(vehicle, "FortAthenaSKPushCannon") || objects.isA(vehicle, "FortMountedCannon"); }

}

CannonScan scanCannonTarget(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t skipChest, std::size_t sampleOffset, std::uint32_t playerAvoidanceMeters, bool avoidRareChests, bool testMode, const std::unordered_set<std::uint64_t>* blacklistedChests, std::uint64_t preferredChest, bool requireFlight, bool requireCollisionResponse, ChestCandidateCache* candidateCache) {
    CannonScan result;
    std::string error;
    const auto world = probeWorld(memory, imageBase, error);
    if (!world) { result.failure = CannonScanFailure::WorldProbe; return result; }
    GameObjects objects(memory, imageBase);
    if (!objects.valid()) { result.status = CallStatus::WrongBuild; return result; }
    std::uint64_t controller{};
    std::uint64_t pawn{};
    std::uint64_t vehicle{};
    Overlay::Vector3 pawnPosition{};
    if (!localContext(memory, objects, *world, controller, pawn, vehicle, pawnPosition)) { result.status = CallStatus::NoCannon; return result; }
    if (!objects.isA(controller, "FortPlayerController")) { result.status = CallStatus::WrongBuild; return result; }
    const bool characterVehicle = objects.isA(vehicle, "FortCharacterVehicle");
    if (!characterVehicle && !objects.isA(vehicle, "FortAthenaVehicle")) { result.status = CallStatus::NoCannon; return result; }
    const std::uint64_t vehicleRoot = pointerAt(memory, vehicle + Offsets::ActorRootComponent);
    const std::uint64_t setLocationFunction = requireFlight ? 0 : objects.findFunction("Actor", "K2_SetActorLocationAndRotation");
    if (!requireFlight && !setLocationFunction) { result.status = CallStatus::WrongBuild; return result; }
    std::uint64_t velocityFunction{};
    if (requireFlight) {
        velocityFunction = resolveVelocityFunction(objects, imageBase);
        if (!velocityFunction || !objects.isA(vehicleRoot, "PrimitiveComponent")) { result.status = CallStatus::PhysicsUnavailable; return result; }
    }
    if (candidateCache) candidateCache->begin(world->world);
    const auto actors = probeActors(memory, imageBase, *world, error, candidateCache ? 1024 : 4096, true, sampleOffset);
    if (!actors && (!candidateCache || !candidateCache->size())) { result.status = CallStatus::NoWorld; result.failure = CannonScanFailure::ActorProbe; return result; }
    if (actors && actors->arrayDrifted && !candidateCache) { result.status = CallStatus::NoWorld; result.failure = CannonScanFailure::ActorArrayDrift; return result; }
    std::optional<std::vector<Overlay::Vector3>> players;
    if (playerAvoidanceMeters) {
        players = otherPlayerPositions(memory, *world, pawn);
        if (!players) { result.status = CallStatus::PlayerDataUnavailable; return result; }
    }
    if (candidateCache) {
        if (actors) {
            for (const auto& actor : actors->actors) candidateCache->observe(actor);
        }
    }
    const ActorProbeEntry* best{};
    ActorProbeEntry cachedSelection{};
    double bestDistance = std::numeric_limits<double>::infinity();
    bool playerNearby{};
    constexpr double MaxDistanceSquared = 25000.0 * 25000.0;
    if (candidateCache) {
        for (const auto& candidate : candidateCache->ordered(pawnPosition, skipChest, avoidRareChests, preferredChest)) {
            if (blacklistedChests && blacklistedChests->count(candidate.actor)) continue;
            if (players && playerNearChest(*players, candidate.position, playerAvoidanceMeters)) { playerNearby = true; continue; }
            Overlay::Vector3 currentPosition{};
            std::uint64_t attachParent{};
            if (pointerAt(memory, candidate.actor + Offsets::ObjectClass) != candidate.type || pointerAt(memory, candidate.actor + Offsets::ActorRootComponent) != candidate.root || !read(memory, candidate.root + Offsets::SceneComponentAttachParent, attachParent) || attachParent || !read(memory, candidate.root + Offsets::SceneComponentRelativeLocation, currentPosition) || !std::isfinite(currentPosition.x) || !std::isfinite(currentPosition.y) || !std::isfinite(currentPosition.z) || !farmableChest(memory, candidate.actor)) { candidateCache->invalidate(candidate.actor); continue; }
            if (distanceSquared(pawnPosition, currentPosition) > MaxDistanceSquared) { candidateCache->invalidate(candidate.actor); continue; }
            if (players && playerNearChest(*players, currentPosition, playerAvoidanceMeters)) { playerNearby = true; continue; }
            cachedSelection.actor = candidate.actor;
            cachedSelection.type = candidate.type;
            cachedSelection.root = candidate.root;
            cachedSelection.kind = ActorKind::Chest;
            cachedSelection.relativePosition = currentPosition;
            cachedSelection.rareChest = candidate.rare;
            best = &cachedSelection;
            break;
        }
    } else {
        for (const auto& actor : actors->actors) {
            if (actor.kind != ActorKind::Chest || !eligibleChestRarity(actor.rareChest, avoidRareChests) || actor.searched || actor.buried || !actor.unattached || !actor.relativePosition || !actor.root || actor.actor == skipChest || (blacklistedChests && blacklistedChests->count(actor.actor)) || !farmableChest(memory, actor.actor)) continue;
            const double distance = distanceSquared(pawnPosition, *actor.relativePosition);
            if (distance > MaxDistanceSquared) continue;
            if (players && playerNearChest(*players, *actor.relativePosition, playerAvoidanceMeters)) { playerNearby = true; continue; }
            if (actor.actor == preferredChest) { best = &actor; break; }
            if (distance < bestDistance) { bestDistance = distance; best = &actor; }
        }
    }
    if (!best) { result.status = playerNearby ? CallStatus::PlayerNearby : CallStatus::NoChest; return result; }
    Rotator chestRotation{};
    if (!read(memory, best->root + Offsets::SceneComponentRelativeRotation, chestRotation) || !std::isfinite(chestRotation.yaw)) { result.status = CallStatus::NoChest; return result; }
    CannonTarget target{};
    target.imageBase = imageBase;
    target.world = world->world;
    target.gameState = world->gameState;
    target.viewport = world->viewport;
    target.controller = controller;
    target.pawn = pawn;
    target.vehicle = vehicle;
    target.chest = best->actor;
    target.chestClass = best->type;
    target.vehicleClass = pointerAt(memory, vehicle + Offsets::ObjectClass);
    target.setLocationFunction = setLocationFunction;
    target.physicsComponent = requireFlight ? vehicleRoot : 0;
    target.setVelocityFunction = velocityFunction;
    target.cannonVehicle = WireVersion >= 7 && requireFlight && cannonVehicle(objects, vehicle);
    target.setAngularDampingFunction = target.cannonVehicle ? resolveAngularDampingFunction(objects, imageBase) : 0;
    if (target.cannonVehicle && !target.setAngularDampingFunction) { result.status = CallStatus::PhysicsUnavailable; return result; }
    target.setCollisionResponseFunction = target.cannonVehicle && requireCollisionResponse ? resolveCollisionResponseFunction(objects, imageBase) : 0;
    target.rareChest = *best->rareChest;
    target.characterVehicle = characterVehicle;
    target.testMode = testMode;
    target.chestLocation = *best->relativePosition;
    target.location = testMode ? testTeleportDestination(pawnPosition, target.chestLocation) : target.chestLocation;
    target.rotation.yaw = std::remainder(chestRotation.yaw + 180.0, 360.0);
    if (!validTarget(target)) { result.status = CallStatus::NoChest; return result; }
    result.target = target;
    result.status = CallStatus::Ok;
    return result;
}

VehicleFlightScan scanVehicleFlightContext(ProcessMemory& memory, std::uint64_t imageBase, bool requireCollisionResponse) {
    VehicleFlightScan result;
    std::string error;
    const auto world = probeWorld(memory, imageBase, error);
    if (!world) return result;
    GameObjects objects(memory, imageBase);
    if (!objects.valid()) { result.status = CallStatus::WrongBuild; return result; }
    std::uint64_t controller{};
    std::uint64_t pawn{};
    std::uint64_t vehicle{};
    Overlay::Vector3 position{};
    if (!localContext(memory, objects, *world, controller, pawn, vehicle, position)) { result.status = CallStatus::NoCannon; return result; }
    if (!objects.isA(controller, "FortPlayerController") || (!objects.isA(vehicle, "FortCharacterVehicle") && !objects.isA(vehicle, "FortAthenaVehicle"))) { result.status = CallStatus::InvalidTarget; return result; }
    const std::uint64_t root = pointerAt(memory, vehicle + Offsets::ActorRootComponent);
    const std::uint64_t velocityFunction = resolveVelocityFunction(objects, imageBase);
    if (!root || !velocityFunction || !objects.isA(root, "PrimitiveComponent")) { result.status = CallStatus::PhysicsUnavailable; return result; }
    const bool cannon = WireVersion >= 7 && cannonVehicle(objects, vehicle);
    const std::uint64_t angularDampingFunction = cannon ? resolveAngularDampingFunction(objects, imageBase) : 0;
    if (cannon && !angularDampingFunction) { result.status = CallStatus::PhysicsUnavailable; return result; }
    const std::uint64_t collisionResponseFunction = cannon && requireCollisionResponse ? resolveCollisionResponseFunction(objects, imageBase) : 0;
    if (cannon && requireCollisionResponse && !collisionResponseFunction) { result.status = CallStatus::PhysicsUnavailable; return result; }
    result.context = VehicleFlightContext{imageBase, world->world, world->gameState, world->viewport, controller, pawn, vehicle, pointerAt(memory, vehicle + Offsets::ObjectClass), root, velocityFunction, angularDampingFunction, collisionResponseFunction, cannon};
    result.status = CallStatus::Ok;
    return result;
}

}
