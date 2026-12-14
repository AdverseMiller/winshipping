#pragma once

#include "memory/ProcessMemory.hpp"

#include <cstdint>
#include <unordered_set>

namespace Winshipping::Ps4::Shell {

bool collectWorldActorPointers(ProcessMemory& memory, std::uint64_t world, std::unordered_set<std::uint64_t>& actors);
std::uint64_t findNewOwnedBoatMissile(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t world, const std::unordered_set<std::uint64_t>& baseline, std::uint64_t pawn, std::uint64_t boat, std::uint64_t weapon);

}
