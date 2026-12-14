#pragma once

#include "memory/ProcessMemory.hpp"

#include <cstdint>
#include <string_view>

namespace Winshipping::Ps4::Agent {

class GameObjects {
  public:
    GameObjects(ProcessMemory& memory, std::uint64_t imageBase) : memory_(memory), imageBase_(imageBase) {}
    bool valid();
    std::uint64_t findFunction(std::string_view owner, std::string_view name);
    std::uint64_t findFunction(std::uint32_t index, std::string_view owner, std::string_view name, std::uint32_t parameterSpan);
    std::uint64_t findFunctionByName(std::string_view owner, std::string_view name, std::uint32_t parameterSpan);
    bool isA(std::uint64_t object, std::string_view className);
    bool sameClass(std::uint64_t object, std::uint64_t expectedClass);
    std::uint64_t resolveWeakObject(std::int32_t index, std::int32_t serial);

  private:
    bool name(std::uint32_t index, std::string_view expected);
    ProcessMemory& memory_;
    std::uint64_t imageBase_{};
    std::uint32_t currentBlock_{};
    bool initialized_{};
};

}
