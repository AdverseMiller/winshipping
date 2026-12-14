#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/ChestEligibility.hpp"

#include <cassert>
#include <cstdint>
#include <unordered_map>

using namespace Winshipping::Ps4::Agent;

namespace {

class Flags final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        if (output.size() != 1) return -1;
        const auto found = values.find(address);
        if (found == values.end()) return -1;
        output.data()[0] = found->second;
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { return -1; }
    std::unordered_map<std::uint64_t, std::uint8_t> values;
};

}

int main() {
    constexpr std::uint64_t chest = 0x10000;
    Flags flags;
    flags.values[chest + Offsets::BuildingContainerSearchedFlags] = 0;
    flags.values[chest + Offsets::ActorDamageFlags] = Offsets::ActorCanBeDamagedMask;
    flags.values[chest + Offsets::ActorDestroyFlags] = 0;
    flags.values[chest + Offsets::BuildingInvulnerableFlags] = 0;
    flags.values[chest + Offsets::BuildingDestructionFlags] = 0;
    assert(farmableChest(flags, chest));
    assert(!consumedChest(flags, chest));
    flags.values[chest + Offsets::BuildingContainerSearchedFlags] = Offsets::BuildingContainerSearchedMask;
    assert(!farmableChest(flags, chest));
    assert(consumedChest(flags, chest));
    flags.values[chest + Offsets::BuildingContainerSearchedFlags] = 0;
    flags.values[chest + Offsets::BuildingDestructionFlags] = Offsets::BuildingDestroyedMask;
    assert(!farmableChest(flags, chest));
    assert(consumedChest(flags, chest));
    flags.values.erase(chest + Offsets::BuildingDestructionFlags);
    assert(!farmableChest(flags, chest));
    assert(!consumedChest(flags, chest));
}
