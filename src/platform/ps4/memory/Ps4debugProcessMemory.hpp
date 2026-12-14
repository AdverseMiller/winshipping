#pragma once

#include "memory/ProcessMemory.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace Winshipping::Ps4 {

using PidReadMemory = std::int32_t (*)(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length);

struct Ps4debugReadStatistics {
    std::uint64_t calls{};
    std::uint64_t requestedBytes{};
    std::uint64_t failedCalls{};
};

class Ps4debugProcessMemory final : public ProcessMemory {
  public:
    static constexpr std::size_t MaximumReadBytes = 65536;
    static constexpr std::size_t MaximumBatchBytes = 1048576;
    static constexpr std::size_t MaximumBatchRequests = 4096;

    Ps4debugProcessMemory(std::int32_t pid, PidReadMemory read);

    int read(std::uint64_t address, MutableBytes output) override;
    int readBatch(MutableReadRequests reads) override;
    int write(std::uint64_t address, ConstBytes input) override;
    std::int32_t pid() const;
    // Bracket synchronous scene reads on the scanner thread to collect one frame's syscall attempts.
    void beginReadStatistics();
    Ps4debugReadStatistics endReadStatistics();

  private:
    std::int32_t performRead(std::uint64_t address, void* destination, std::size_t length);
    std::int32_t pid_{};
    PidReadMemory read_{};
    std::atomic<bool> statisticsActive_{false};
    std::atomic<std::uint64_t> statisticsCalls_{0};
    std::atomic<std::uint64_t> statisticsBytes_{0};
    std::atomic<std::uint64_t> statisticsFailures_{0};
    std::mutex readMutex_;
    std::vector<std::uint8_t> readStaging_;
    std::mutex batchMutex_;
    std::vector<std::size_t> batchOrder_;
    std::vector<std::size_t> batchOffsets_;
    std::vector<std::uint8_t> batchResults_;
    std::vector<std::uint8_t> batchGroup_;
};

std::int32_t readPs4debugProcess(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length);

}
