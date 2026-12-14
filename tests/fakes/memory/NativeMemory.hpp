#pragma once

#include "memory/ProcessMemory.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <unordered_map>

class GuestProcess : public ProcessMemory {
public:
    std::unordered_map<std::uint64_t, std::uint64_t> pointers;
    std::unordered_map<std::uint64_t, std::uint8_t> bytes;

    int read(std::uint64_t address, MutableBytes output) override {
        const auto found = pointers.find(address);
        if (output.size() == sizeof(std::uint8_t)) {
            const auto byte = bytes.find(address);
            if (byte == bytes.end()) return -1;
            std::memcpy(output.data(), &byte->second, output.size());
            return 0;
        }
        if (found == pointers.end() || output.size() != sizeof(std::uint64_t)) return -1;
        std::memcpy(output.data(), &found->second, output.size());
        return 0;
    }
    int write(std::uint64_t, ConstBytes) override { return -1; }
};
