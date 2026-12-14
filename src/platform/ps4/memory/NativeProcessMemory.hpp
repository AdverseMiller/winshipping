#pragma once

#include "memory/ProcessMemory.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Winshipping::Ps4 {

using QueryMemoryProtection = std::int32_t (*)(void* address, void** mappedBegin, void** mappedEnd, std::int32_t* protection);
using ProtectedRead = std::int32_t (*)(std::uint64_t address, void* destination, std::size_t length);

class NativeProcessMemory final : public ProcessMemory {
public:
    NativeProcessMemory(QueryMemoryProtection query, std::int32_t cpuReadProtection, ProtectedRead protectedRead);

    int read(std::uint64_t address, MutableBytes output) override;
    int readBatch(MutableReadRequests reads) override;
    int write(std::uint64_t address, ConstBytes input) override;

private:
    QueryMemoryProtection query_{};
    std::int32_t cpuReadProtection_{};
    ProtectedRead protectedRead_{};
    std::vector<std::uint8_t> heapStaging_;
    std::vector<std::size_t> batchOrder_;
    std::vector<std::size_t> batchOffsets_;
    std::vector<std::uint8_t> batchResults_;
    std::vector<std::uint8_t> batchGroup_;
};

}
