#include "platform/ps4/agent/ReflectedCallExecutor.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/GameObjects.hpp"
#include "platform/ps4/WorldProbe.hpp"
#include "overlay/Projection.hpp"

#include <string>
#include <string_view>
#include <cmath>

namespace Winshipping::Ps4::Agent {
namespace {

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }

std::string_view boundedName(const char* value, std::size_t capacity) {
    const char* end = static_cast<const char*>(__builtin_memchr(value, 0, capacity));
    return end ? std::string_view(value, static_cast<std::size_t>(end - value)) : std::string_view{};
}

bool localContextMatches(ProcessMemory& memory, const ReflectedCall& call) {
    std::string error;
    const auto world = probeWorld(memory, call.imageBase, error);
    if (!world || world->world != call.world) return false;
    std::uint64_t gameInstance{};
    std::uint64_t players{};
    std::uint64_t localPlayer{};
    std::uint64_t controller{};
    std::uint64_t pawn{};
    return read(memory, world->world + Offsets::WorldOwningGameInstance, gameInstance) && gameInstance && read(memory, gameInstance + Offsets::GameInstanceLocalPlayers, players) && players && read(memory, players, localPlayer) && localPlayer && read(memory, localPlayer + Offsets::LocalPlayerPlayerController, controller) && controller == call.controller && read(memory, controller + Offsets::PlayerControllerAcknowledgedPawn, pawn) && pawn == call.pawn;
}

bool guardMatches(ProcessMemory& memory, GameObjects& objects, const ReflectedCall& call) {
    if (!call.guardObject) return true;
    if (!objects.sameClass(call.guardObject, call.guardClass)) return false;
    if (!call.guardDistanceCentimeters) return true;
    std::uint64_t pawnRoot{};
    std::uint64_t objectRoot{};
    Overlay::Vector3 pawnLocation{};
    Overlay::Vector3 objectLocation{};
    if (!read(memory, call.pawn + Offsets::ActorRootComponent, pawnRoot) || !pawnRoot || !read(memory, call.guardObject + Offsets::ActorRootComponent, objectRoot) || !objectRoot || !read(memory, pawnRoot + Offsets::SceneComponentRelativeLocation, pawnLocation) || !read(memory, objectRoot + Offsets::SceneComponentRelativeLocation, objectLocation)) return false;
    if (!std::isfinite(pawnLocation.x) || !std::isfinite(pawnLocation.y) || !std::isfinite(pawnLocation.z) || !std::isfinite(objectLocation.x) || !std::isfinite(objectLocation.y) || !std::isfinite(objectLocation.z)) return false;
    const double x = pawnLocation.x - objectLocation.x;
    const double y = pawnLocation.y - objectLocation.y;
    const double z = pawnLocation.z - objectLocation.z;
    const double distance = static_cast<double>(call.guardDistanceCentimeters);
    return x * x + y * y + z * z <= distance * distance;
}

}

CallStatus executeReflectedCall(ProcessMemory& memory, ReflectedCall& call, ProcessEvent processEvent) {
    if (!validReflectedCall(call) || !processEvent) return CallStatus::Invalid;
    if (!localContextMatches(memory, call)) return CallStatus::NoWorld;
    GameObjects objects(memory, call.imageBase);
    const std::string_view owner = boundedName(call.owner, sizeof(call.owner));
    const std::string_view name = boundedName(call.function, sizeof(call.function));
    if (!objects.isA(call.controller, "FortPlayerController")) return CallStatus::InvalidController;
    if (!objects.isA(call.target, owner)) return CallStatus::InvalidTarget;
    if (!guardMatches(memory, objects, call)) return CallStatus::InvalidGuard;
    const std::uint64_t function = objects.findFunction(call.functionIndex, owner, name, call.parameterSize);
    if (!function) return CallStatus::WrongBuild;
    processEvent(reinterpret_cast<void*>(call.target), reinterpret_cast<void*>(function), call.parameters);
    return CallStatus::Ok;
}

}
