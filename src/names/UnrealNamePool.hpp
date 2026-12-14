#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

class ProcessMemory;

namespace Winshipping::Names {

class UnrealNamePool {
  public:
    UnrealNamePool(ProcessMemory& memory, std::uint64_t imageBase);
    bool valid() const { return valid_; }
    std::optional<std::string> resolve(std::uint32_t encoded);
  private:
    std::optional<std::string> byIndex(std::uint32_t index, unsigned depth);
    ProcessMemory& memory_;
    std::uint64_t table_{};
    std::uint32_t currentBlock_{};
    bool valid_{};
    std::unordered_map<std::uint32_t, std::string> cache_;
};

}
