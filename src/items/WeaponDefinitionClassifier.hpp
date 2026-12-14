#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

class ProcessMemory;

namespace Winshipping::Items {

class WeaponDefinitionClassifier {
public:
    bool initialize(ProcessMemory& memory, std::uint64_t imageBase);
    std::optional<bool> classify(ProcessMemory& memory, std::uint64_t definition);
    void reset();

private:
    std::uint64_t imageBase_{};
    std::uint64_t weaponClass_{};
    std::uint64_t worldItemClass_{};
    std::unordered_map<std::uint64_t, bool> classCache_;
};

}
