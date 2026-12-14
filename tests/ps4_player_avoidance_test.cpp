#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/PlayerAvoidance.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <unordered_map>

using namespace Winshipping::Ps4;

namespace {

struct RemoteArray { std::uint64_t data; std::int32_t count; std::int32_t capacity; };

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
        const auto* data = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes[address + index] = data[index];
    }

    std::unordered_map<std::uint64_t, std::uint8_t> bytes;
};

}

int main() {
    FixtureMemory memory;
    constexpr std::uint64_t gameState = 0x100000;
    constexpr std::uint64_t data = 0x110000;
    constexpr std::uint64_t localState = 0x120000;
    constexpr std::uint64_t otherState = 0x130000;
    constexpr std::uint64_t localPawn = 0x140000;
    constexpr std::uint64_t otherPawn = 0x150000;
    constexpr std::uint64_t otherRoot = 0x160000;
    constexpr std::uint64_t vehicleRoot = 0x170000;
    memory.put(gameState + Offsets::GameStatePlayerArray, RemoteArray{data, 2, 2});
    memory.put(data, localState);
    memory.put(data + 8, otherState);
    memory.put(localState + Offsets::PlayerStatePawnPrivate, localPawn);
    memory.put(otherState + Offsets::PlayerStatePawnPrivate, otherPawn);
    memory.put(otherPawn + Offsets::ActorRootComponent, otherRoot);
    memory.put(otherRoot + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    memory.put(otherRoot + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{1000, 2000, 300});
    const WorldProbe world{0, 0, 0, gameState, 2};
    auto players = Agent::otherPlayerPositions(memory, world, localPawn);
    assert(players && players->size() == 1);
    assert(Agent::playerNearChest(*players, {1100, 2000, 300}, 2));
    assert(!Agent::playerNearChest(*players, {1400, 2000, 300}, 2));
    memory.put(otherRoot + Offsets::SceneComponentAttachParent, vehicleRoot);
    memory.put(vehicleRoot + Offsets::SceneComponentAttachParent, std::uint64_t{0});
    memory.put(vehicleRoot + Offsets::SceneComponentRelativeLocation, Winshipping::Overlay::Vector3{5000, 6000, 300});
    players = Agent::otherPlayerPositions(memory, world, localPawn);
    assert(players && players->size() == 1 && players->front().x == 5000);
    memory.put(vehicleRoot + Offsets::SceneComponentAttachParent, otherRoot);
    assert(!Agent::otherPlayerPositions(memory, world, localPawn));
}
