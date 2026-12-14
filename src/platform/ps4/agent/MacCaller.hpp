#pragma once

#include <cstdint>

namespace Winshipping::Ps4::Agent {

enum class MacCaller { Other, Eboot, Eos };

constexpr MacCaller classifyMacCaller(std::uintptr_t address, std::uintptr_t ebootBegin, std::uintptr_t ebootEnd, std::uintptr_t eosBegin, std::uintptr_t eosEnd) {
    if (address >= ebootBegin && address < ebootEnd) return MacCaller::Eboot;
    if (address >= eosBegin && address < eosEnd) return MacCaller::Eos;
    return MacCaller::Other;
}

}
