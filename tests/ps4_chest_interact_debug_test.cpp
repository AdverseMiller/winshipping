#include "platform/ps4/display/shell/runtime/ChestInteractDebug.hpp"
#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/agent/GameObjects.hpp"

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
bool resultReady{};

}

extern "C" int shell_agent_submit_reflected(const void* request, size_t length) {
    if (length != sizeof(Agent::ReflectedCall)) return -1;
    std::memcpy(&latest, request, length);
    calls.push_back(latest);
    resultReady = true;
    return 1;
}

extern "C" int shell_agent_take_reflected_result(void* result, size_t length, int* status) {
    if (!resultReady || length != sizeof(Agent::ReflectedCall)) return 0;
    std::memcpy(result, &latest, length);
    *status = static_cast<int>(Agent::CallStatus::Ok);
    resultReady = false;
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
    constexpr std::uint64_t chest = 0x180000;
    constexpr std::uint64_t chestRoot = 0x190000;
    constexpr std::uint64_t chestClass = 0x1a0000;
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
    memory.put(chest + Offsets::ObjectClass, chestClass);
    memory.put(chest + Offsets::ActorRootComponent, chestRoot);
    memory.put(chest + Offsets::BuildingContainerSearchedFlags, std::uint8_t{});
    memory.put(chest + Offsets::BuildingContainerBuriedFlags, std::uint8_t{});
    memory.put(chestRoot + Offsets::SceneComponentRelativeLocation, Vector3{100, 0, 0});
    ActorProbeResult actors;
    ActorProbeEntry entry;
    entry.actor = chest;
    entry.type = chestClass;
    entry.root = chestRoot;
    entry.kind = ActorKind::Chest;
    entry.relativePosition = Vector3{100, 0, 0};
    entry.unattached = true;
    actors.actors.push_back(entry);
    const WorldProbe world{0, 0, worldAddress, 0x1b0000, 0};
    Shell::ChestInteractDebug debug;
    const auto now = std::chrono::steady_clock::now();
    debug.tick(memory, imageBase, world, &actors, true, now);
    assert(calls.size() == 1 && std::strcmp(calls[0].function, "ServerNotifyStartLongUse") == 0 && calls[0].guardDistanceCentimeters == 200 && calls[0].parameterSize == 0x9);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(1));
    assert(calls.size() == 1);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(752));
    assert(calls.size() == 2 && std::strcmp(calls[1].function, "ServerAttemptInteract") == 0 && calls[1].parameters[0x10] == 2);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(753));
    assert(calls.size() == 3 && std::strcmp(calls[2].function, "ServerNotifyEndLongUse") == 0 && calls[2].parameters[8] == 1 && calls[2].parameterSize == 0xa);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::milliseconds(754));
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::seconds(3));
    assert(calls.size() == 4);
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::seconds(3) + std::chrono::milliseconds(1));
    debug.tick(memory, imageBase, world, &actors, false, now + std::chrono::seconds(3) + std::chrono::milliseconds(2));
    assert(calls.size() == 5 && calls.back().parameters[8] == 0 && calls.back().guardDistanceCentimeters == 0);
    debug.tick(memory, imageBase, world, &actors, false, now + std::chrono::seconds(3) + std::chrono::milliseconds(3));
    memory.put(chestRoot + Offsets::SceneComponentRelativeLocation, Vector3{300, 0, 0});
    debug.tick(memory, imageBase, world, &actors, true, now + std::chrono::seconds(6));
    assert(calls.size() == 5);

    struct ObjectArray { std::uint64_t chunks; std::int32_t count; std::int32_t capacity; std::int32_t chunkCount; std::int32_t chunkCapacity; };
    struct ObjectItem { std::uint64_t packed; std::uint32_t low; std::int32_t serial; std::uint8_t tail[8]; };
    struct WeakObject { std::int32_t index; std::int32_t serial; };
    static_assert(sizeof(ObjectArray) == 24 && sizeof(ObjectItem) == 24);
    constexpr std::uint64_t chunkPointers = 0x30000000;
    constexpr std::uint64_t secondChunk = 0x40000000;
    constexpr std::uint64_t nameBlock = 0x50000000;
    constexpr std::uint64_t secondNameBlock = 0x51000000;
    constexpr std::uint64_t containerClass = 0x1b0000;
    constexpr std::uint64_t component = 0x1d0000;
    constexpr std::uint64_t componentClass = 0x1c0000;
    constexpr std::uint64_t context = 0x1e0000;
    memory.put(imageBase + Offsets::GObjects, ObjectArray{chunkPointers, 70002, 70002, 2, 2});
    memory.put(chunkPointers + 8, secondChunk);
    const auto itemFor = [&](std::uint64_t address, std::int32_t serial) { return ObjectItem{(address >> 3) & 0x3FFF00000000ULL, static_cast<std::uint32_t>(address >> 3), serial, {}}; };
    memory.put(secondChunk + 24 * (70000 - 65536), itemFor(chest, 123));
    memory.put(secondChunk + 24 * (70001 - 65536), itemFor(component, 124));
    memory.put(chest + Offsets::ObjectInternalIndex, std::int32_t{70000});
    memory.put(component + Offsets::ObjectInternalIndex, std::int32_t{70001});
    memory.put(component + Offsets::ObjectClass, componentClass);
    memory.put(chestClass + Offsets::StructSuper, containerClass);
    memory.put(chestClass + Offsets::ObjectName, std::uint32_t{300});
    memory.put(containerClass + Offsets::ObjectName, std::uint32_t{65536 + 100});
    memory.put(containerClass + Offsets::StructSuper, std::uint64_t{});
    memory.put(componentClass + Offsets::ObjectName, std::uint32_t{200});
    memory.put(componentClass + Offsets::StructSuper, std::uint64_t{});
    memory.put(imageBase + Offsets::GNames, std::array<std::uint32_t, 2>{1, 1024});
    memory.put(imageBase + Offsets::GNames + 8, nameBlock);
    memory.put(imageBase + Offsets::GNames + 16, secondNameBlock);
    const auto putName = [&](std::uint32_t index, const char* value) {
        const std::size_t length = std::strlen(value);
        const std::uint64_t entryAddress = (index >> 16 ? secondNameBlock : nameBlock) + (index & 0xffff) * 2;
        memory.put(entryAddress, static_cast<std::uint16_t>(length << 6));
        for (std::size_t indexByte = 0; indexByte < length; ++indexByte) memory.put(entryAddress + 2 + indexByte, static_cast<std::uint8_t>(value[indexByte]));
    };
    putName(0, "None");
    putName(65536 + 100, "BuildingContainer");
    putName(200, "PrimitiveComponent");
    putName(300, "CreativeChest");
    Agent::GameObjects freshObjects(memory, imageBase);
    assert(freshObjects.isA(chest, "BuildingContainer"));
    memory.put(interaction + Offsets::InteractionResponse, context);
    memory.put(interaction + Offsets::PossibleInteractContextInfo, context);
    memory.put(context + Offsets::InteractContextReceivingActor, WeakObject{70000, 123});
    memory.put(context + Offsets::InteractContextComponent, WeakObject{70001, 124});
    memory.put(context + Offsets::InteractContextRequiredDuration, 2.5f);
    memory.put(context + Offsets::InteractContextAttempted, std::uint8_t{});
    memory.put(chestRoot + Offsets::SceneComponentRelativeLocation, Vector3{100, 0, 0});
    Shell::ChestInteractDebug direct;
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10));
    assert(calls.size() == 6 && std::strcmp(calls.back().function, "ServerNotifyStartLongUse") == 0);
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10) + std::chrono::milliseconds(1));
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10) + std::chrono::milliseconds(2500));
    assert(calls.size() == 6);
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10) + std::chrono::milliseconds(2602));
    std::uint64_t selectedComponent{};
    std::memcpy(&selectedComponent, calls.back().parameters + 8, sizeof(selectedComponent));
    assert(calls.size() == 7 && selectedComponent == component && calls.back().parameters[0x10] == 2);
    memory.put(context + Offsets::InteractContextReceivingActor, WeakObject{70000, 125});
    Shell::ChestInteractDebug stale;
    stale.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(20));
    assert(calls.size() == 7);
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10) + std::chrono::milliseconds(2603));
    assert(calls.size() == 8 && std::strcmp(calls.back().function, "ServerNotifyEndLongUse") == 0);
    memory.put(chest + Offsets::BuildingContainerSearchedFlags, Offsets::BuildingContainerSearchedMask);
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10) + std::chrono::milliseconds(2604));
    constexpr std::uint64_t secondChest = 0x1f0000;
    constexpr std::uint64_t secondRoot = 0x1f1000;
    memory.put(imageBase + Offsets::GObjects, ObjectArray{chunkPointers, 70003, 70003, 2, 2});
    memory.put(secondChunk + 24 * (70002 - 65536), itemFor(secondChest, 125));
    memory.put(secondChest + Offsets::ObjectInternalIndex, std::int32_t{70002});
    memory.put(secondChest + Offsets::ObjectClass, chestClass);
    memory.put(secondChest + Offsets::ActorRootComponent, secondRoot);
    memory.put(secondChest + Offsets::BuildingContainerSearchedFlags, std::uint8_t{});
    memory.put(secondChest + Offsets::BuildingContainerBuriedFlags, std::uint8_t{});
    memory.put(secondRoot + Offsets::SceneComponentRelativeLocation, Vector3{100, 0, 0});
    memory.put(context + Offsets::InteractContextReceivingActor, WeakObject{70002, 125});
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10) + std::chrono::milliseconds(2804));
    assert(calls.size() == 8);
    direct.tick(memory, imageBase, world, nullptr, true, now + std::chrono::seconds(10) + std::chrono::milliseconds(2855));
    assert(calls.size() == 9 && std::strcmp(calls.back().function, "ServerNotifyStartLongUse") == 0);
    memory.put(chest + Offsets::BuildingContainerSearchedFlags, std::uint8_t{});
    Shell::ChestInteractDebug locked;
    locked.tick(memory, imageBase, world, &actors, true, now + std::chrono::seconds(30), chest);
    assert(calls.size() == 10 && calls.back().guardObject == chest && calls.back().target == interaction);
    assert(locked.busy());
    memory.put(chest + Offsets::BuildingContainerSearchedFlags, Offsets::BuildingContainerSearchedMask);
    resultReady = false;
    locked.tick(memory, imageBase, world, &actors, false, now + std::chrono::seconds(30) + std::chrono::milliseconds(1), chest);
    assert(locked.busy() && calls.size() == 10);
    resultReady = true;
    locked.tick(memory, imageBase, world, &actors, false, now + std::chrono::seconds(30) + std::chrono::milliseconds(2), chest);
    assert(locked.busy() && calls.size() == 11 && std::strcmp(calls.back().function, "ServerNotifyEndLongUse") == 0);
    locked.tick(memory, imageBase, world, &actors, false, now + std::chrono::seconds(30) + std::chrono::milliseconds(3), chest);
    assert(!locked.busy());
}
