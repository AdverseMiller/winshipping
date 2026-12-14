#include "Offsets.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <unordered_map>

namespace {

class FixtureMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto byte = bytes_.find(address + index);
            if (byte == bytes_.end()) return -1;
            output.data()[index] = byte->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }

    template <typename T> void put(std::uint64_t address, const T& value) {
        const auto* source = reinterpret_cast<const std::uint8_t*>(&value);
        for (std::size_t index = 0; index < sizeof(value); ++index) bytes_[address + index] = source[index];
    }

    void putBuild(std::uint64_t address, const std::string& build) {
        std::array<std::uint8_t, 96> bytes{};
        for (std::size_t index = 0; index < build.size() && index < bytes.size() / 2 - 1; ++index) bytes[index * 2] = static_cast<std::uint8_t>(build[index]);
        put(address, bytes);
    }

  private:
    std::unordered_map<std::uint64_t, std::uint8_t> bytes_;
};

void populate(FixtureMemory& memory, std::uint64_t base) {
    constexpr std::uint64_t engine = 0x10010000;
    constexpr std::uint64_t viewport = 0x10020000;
    constexpr std::uint64_t world = 0x10030000;
    constexpr std::uint64_t gameState = 0x10040000;
    constexpr std::uint64_t players = 0x10050000;
    constexpr std::uint64_t firstPlayer = 0x10060000;
    memory.putBuild(base + Offsets::BuildStringRva, std::string(Offsets::BuildString));
    memory.put(base + Offsets::GEngine, engine);
    memory.put(engine + Offsets::GameViewport, viewport);
    memory.put(viewport + Offsets::ViewportWorld, world);
    memory.put(world + Offsets::WorldGameState, gameState);
    memory.put(gameState + Offsets::GameStatePlayerArray, players);
    memory.put(gameState + Offsets::GameStatePlayerArray + 8, std::int32_t{2});
    memory.put(gameState + Offsets::GameStatePlayerArray + 12, std::int32_t{8});
    memory.put(players, firstPlayer);
}

}

int main() {
    constexpr std::uint64_t base = 0x32000000;
    FixtureMemory memory;
    populate(memory, base);
    std::string error;
    const auto world = Winshipping::Ps4::probeWorld(memory, base, error);
    assert(world && world->engine == 0x10010000 && world->viewport == 0x10020000 && world->world == 0x10030000 && world->gameState == 0x10040000 && world->playerStates == 2);
    memory.putBuild(base + Offsets::BuildStringRva, "++Fortnite+Release-43.10-CL-OLD");
    error.clear();
    assert(!Winshipping::Ps4::probeWorld(memory, base, error) && error.find("expected") != std::string::npos);
    memory.putBuild(base + Offsets::BuildStringRva, std::string(Offsets::BuildString));
    memory.put(0x10040000 + Offsets::GameStatePlayerArray + 8, std::int32_t{257});
    error.clear();
    assert(!Winshipping::Ps4::probeWorld(memory, base, error) && error.find("bounds") != std::string::npos);
    memory.put(0x10040000 + Offsets::GameStatePlayerArray + 8, std::int32_t{2});
    memory.put(0x10050000, std::uint64_t{0});
    error.clear();
    assert(!Winshipping::Ps4::probeWorld(memory, base, error) && error.find("player pointer") != std::string::npos);
    std::cout << "PS4 world probe tests passed\n";
}
