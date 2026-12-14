#include "platform/ps4/display/shell/runtime/VehicleInteractDebug.hpp"
#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CommandWire.hpp"

#include <cassert>
#include <chrono>
#include <cstring>
#include <unordered_map>
#include <vector>

using namespace Winshipping::Ps4;
using Winshipping::Overlay::Vector3;

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto found = bytes.find(address + index);
            if (found == bytes.end()) return -1;
            output.data()[index] = found->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes[address + index] = source[index];
    }

    std::unordered_map<std::uint64_t, std::uint8_t> bytes;
};

std::vector<Agent::ReflectedCall> calls;
Agent::ReflectedCall latest{};
bool ready{};

}

extern "C" int shell_agent_submit_reflected(const void* request, size_t length) {
    if (length != sizeof(Agent::ReflectedCall)) return -1;
    std::memcpy(&latest, request, length);
    calls.push_back(latest);
    ready = true;
    return 1;
}

extern "C" int shell_agent_take_reflected_result(void* result, size_t length, int* status) {
    if (!ready || length != sizeof(Agent::ReflectedCall)) return 0;
    std::memcpy(result, &latest, length);
    *status = static_cast<int>(Agent::CallStatus::Ok);
    ready = false;
    return 1;
}

int main() {
    constexpr std::uint64_t imageBase = 0x400000;
    constexpr std::uint64_t worldAddress = 0x100000;
    constexpr std::uint64_t gameInstance = 0x110000;
    constexpr std::uint64_t players = 0x120000;
    constexpr std::uint64_t localPlayer = 0x130000;
    constexpr std::uint64_t controller = 0x140000;
    constexpr std::uint64_t pawn = 0x150000;
    constexpr std::uint64_t interaction = 0x160000;
    constexpr std::uint64_t pawnRoot = 0x170000;
    constexpr std::uint64_t vehicle = 0x180000;
    constexpr std::uint64_t vehicleRoot = 0x190000;
    constexpr std::uint64_t vehicleClass = 0x1a0000;
    FixtureMemory memory;
    memory.put(worldAddress + Offsets::WorldOwningGameInstance, gameInstance);
    memory.put(gameInstance + Offsets::GameInstanceLocalPlayers, players);
    memory.put(players, localPlayer);
    memory.put(localPlayer + Offsets::LocalPlayerPlayerController, controller);
    memory.put(controller + Offsets::PlayerControllerAcknowledgedPawn, pawn);
    memory.put(controller + Offsets::PlayerControllerInteractionComponent, interaction);
    memory.put(pawn + Offsets::PlayerPawnCurrentVehicle, std::uint64_t{});
    memory.put(pawn + Offsets::ActorRootComponent, pawnRoot);
    memory.put(pawnRoot + Offsets::SceneComponentRelativeLocation, Vector3{});
    memory.put(vehicle + Offsets::ObjectClass, vehicleClass);
    memory.put(vehicle + Offsets::ActorRootComponent, vehicleRoot);
    memory.put(vehicleRoot + Offsets::SceneComponentRelativeLocation, Vector3{100, 0, 0});
    ActorProbeResult actors;
    ActorProbeEntry entry;
    entry.actor = vehicle;
    entry.type = vehicleClass;
    entry.root = vehicleRoot;
    entry.kind = ActorKind::Vehicle;
    entry.relativePosition = Vector3{100, 0, 0};
    entry.unattached = true;
    actors.actors.push_back(entry);
    const WorldProbe world{0, 0, worldAddress, 0x1b0000, 0};
    Shell::VehicleInteractDebug debug;
    const auto now = std::chrono::steady_clock::now();
    debug.tick(memory, imageBase, world, &actors, true, now);
    assert(calls.size() == 1 && std::strcmp(calls.back().function, "ServerAttemptInteract") == 0 && calls.back().parameters[0x10] == 1 && calls.back().guardDistanceCentimeters == 350);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(1));
    assert(calls.size() == 1);
    memory.put(pawn + Offsets::PlayerPawnCurrentVehicle, vehicle);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(2));
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(501));
    assert(calls.size() == 1);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(502));
    assert(calls.size() == 2 && std::strcmp(calls.back().function, "ServerAttemptExitVehicle") == 0 && calls.back().functionIndex == 0x8eeb && calls.back().parameterSize == 0 && calls.back().target == controller);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(503));
    memory.put(pawn + Offsets::PlayerPawnCurrentVehicle, std::uint64_t{});
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(504));
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(1003));
    assert(calls.size() == 2);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(1004));
    assert(calls.size() == 3 && std::strcmp(calls.back().function, "ServerAttemptInteract") == 0);
    debug.tick(memory, imageBase, world, &actors, false, now + std::chrono::milliseconds(1005));
    assert(calls.size() == 3);
    calls.clear();
    ready = false;
    memory.put(pawn + Offsets::PlayerPawnCurrentVehicle, vehicle);
    Shell::VehicleInteractDebug exitOnce;
    exitOnce.tick(memory, imageBase, world, &actors, true, now, Shell::VehicleInteractDebug::Mode::Exit, vehicle);
    assert(calls.size() == 1 && std::strcmp(calls.back().function, "ServerAttemptExitVehicle") == 0);
    exitOnce.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(1), Shell::VehicleInteractDebug::Mode::Exit, vehicle);
    memory.put(pawn + Offsets::PlayerPawnCurrentVehicle, std::uint64_t{});
    exitOnce.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(2), Shell::VehicleInteractDebug::Mode::Exit, vehicle);
    assert(exitOnce.completed() && calls.size() == 1);
    calls.clear();
    Shell::VehicleInteractDebug enterOnce;
    enterOnce.tick(memory, imageBase, world, &actors, true, now, Shell::VehicleInteractDebug::Mode::Enter, vehicle);
    assert(calls.size() == 1 && std::strcmp(calls.back().function, "ServerAttemptInteract") == 0);
    enterOnce.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(1), Shell::VehicleInteractDebug::Mode::Enter, vehicle);
    memory.put(pawn + Offsets::PlayerPawnCurrentVehicle, vehicle);
    enterOnce.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(2), Shell::VehicleInteractDebug::Mode::Enter, vehicle);
    assert(enterOnce.completed() && calls.size() == 1);
}
