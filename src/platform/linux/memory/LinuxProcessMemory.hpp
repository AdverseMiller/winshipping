#pragma once

#include "memory/ProcessMemory.hpp"

#include <sys/types.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Platform::Linux {

std::vector<pid_t> findTargetPids(const std::string& imageName);
std::vector<std::uint64_t> findPeImageCandidates(pid_t pid, const std::string& imageName, std::string* error = nullptr);
std::optional<std::uint64_t> findPeImageBase(pid_t pid, const std::string& imageName);

class LinuxProcessMemory final : public ProcessMemory {
  public:
    LinuxProcessMemory(const LinuxProcessMemory&) = delete;
    LinuxProcessMemory& operator=(const LinuxProcessMemory&) = delete;
    ~LinuxProcessMemory() override;

    static std::unique_ptr<LinuxProcessMemory> attach(pid_t pid, const std::string& helperPath, std::string& error);
    void detach();
    bool attached() const;
    pid_t pid() const { return targetPid_; }
    int read(std::uint64_t address, MutableBytes output) override;
    int write(std::uint64_t address, ConstBytes input) override;
    int readBatch(MutableReadRequests reads) override;

  private:
    LinuxProcessMemory(pid_t targetPid, std::uint64_t targetStartTime, pid_t helperPid, int socket);
    void detachUnlocked();

    pid_t targetPid_{};
    std::uint64_t targetStartTime_{};
    pid_t helperPid_{};
    int socket_{-1};
    mutable std::mutex mutex_;
};

}
