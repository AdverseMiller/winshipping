#pragma once

#include <cstdint>

namespace Winshipping::Memory {

inline bool plausibleUserAddress(std::uint64_t address) {
    return address >= 0x10000 && address <= 0x00007FFFFFFFFFFFULL;
}

inline bool plausibleUserPointer(std::uint64_t address) {
    return plausibleUserAddress(address) && (address & 7) == 0;
}

}
