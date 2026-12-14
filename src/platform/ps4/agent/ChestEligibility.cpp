#include "platform/ps4/agent/ChestEligibility.hpp"

#include "platform/ps4/Offsets.hpp"

namespace Winshipping::Ps4::Agent {
namespace {

bool readFlag(ProcessMemory& memory, std::uint64_t actor, std::uint64_t offset, std::uint8_t& value) { return memory.read(actor + offset, MutableBytes{&value, 1}) == 0; }

}

bool farmableChest(ProcessMemory& memory, std::uint64_t chest) {
    if (chest < 0x10000 || chest > 0x00007FFFFFFFFFFFULL || (chest & 7)) return false;
    std::uint8_t searched{};
    std::uint8_t damage{};
    std::uint8_t destroy{};
    std::uint8_t invulnerable{};
    std::uint8_t destruction{};
    if (!readFlag(memory, chest, Offsets::BuildingContainerSearchedFlags, searched) || !readFlag(memory, chest, Offsets::ActorDamageFlags, damage) || !readFlag(memory, chest, Offsets::ActorDestroyFlags, destroy) || !readFlag(memory, chest, Offsets::BuildingInvulnerableFlags, invulnerable) || !readFlag(memory, chest, Offsets::BuildingDestructionFlags, destruction)) return false;
    return !(searched & Offsets::BuildingContainerSearchedMask) && (damage & Offsets::ActorCanBeDamagedMask) && !(destroy & Offsets::ActorBeingDestroyedMask) && !(invulnerable & Offsets::BuildingInvulnerableMask) && !(destruction & (Offsets::BuildingDestroyedMask | Offsets::BuildingIndestructibleMask));
}

bool consumedChest(ProcessMemory& memory, std::uint64_t chest) {
    if (chest < 0x10000 || chest > 0x00007FFFFFFFFFFFULL || (chest & 7)) return false;
    std::uint8_t searched{};
    std::uint8_t destroy{};
    std::uint8_t destruction{};
    if (readFlag(memory, chest, Offsets::BuildingContainerSearchedFlags, searched) && (searched & Offsets::BuildingContainerSearchedMask)) return true;
    if (readFlag(memory, chest, Offsets::ActorDestroyFlags, destroy) && (destroy & Offsets::ActorBeingDestroyedMask)) return true;
    return readFlag(memory, chest, Offsets::BuildingDestructionFlags, destruction) && (destruction & Offsets::BuildingDestroyedMask);
}

}
