#pragma once

#include "platform/pc/memory/NativeMemory.hpp"

#include <cstdint>
#include <iosfwd>

namespace OffsetProbe {
bool run(GuestProcess &process, std::uint64_t imageBase, std::ostream &output);
}
