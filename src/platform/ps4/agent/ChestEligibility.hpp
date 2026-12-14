#pragma once

#include "memory/ProcessMemory.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Agent {

bool farmableChest(ProcessMemory& memory, std::uint64_t chest);
bool consumedChest(ProcessMemory& memory, std::uint64_t chest);

}
