#pragma once

#include "memory/ProcessMemory.hpp"

#include <sys/types.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace Winshipping::Platform::Linux {

class LinuxDirectMemory final : public ProcessMemory {
  public:
    LinuxDirectMemory(const LinuxDirectMemory&) = delete;
    LinuxDirectMemory& operator=(const LinuxDirectMemory&) = delete;
    ~LinuxDirectMemory() override;

    static std::unique_ptr<LinuxDirectMemory> attach(pid_t pid, std::string& error);
    void detach();
    bool attached() const;
    std::uint64_t startTime() const { return startTime_; }
    int read(std::uint64_t address, MutableBytes output) override;
    int write(std::uint64_t address, ConstBytes input) override;
    int readBatch(MutableReadRequests reads) override;

  private:
    LinuxDirectMemory(pid_t pid, std::uint64_t startTime, int device);
    int transfer(std::uint64_t address, void* data, std::size_t size, bool writing);

    pid_t pid_{};
    std::uint64_t startTime_{};
    int device_{-1};
    mutable std::mutex mutex_;
};

}
