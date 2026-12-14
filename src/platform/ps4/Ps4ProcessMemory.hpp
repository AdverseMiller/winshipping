#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/DebugTransport.hpp"

#include <chrono>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Winshipping::Ps4 {

class Ps4ProcessMemory final : public ProcessMemory {
  public:
    static std::unique_ptr<Ps4ProcessMemory> attachForeground(const std::string& host, std::uint16_t port, const std::string& expectedTitleId, std::string& error);

    int read(std::uint64_t address, MutableBytes output) override;
    int readBatch(MutableReadRequests reads) override;
    int write(std::uint64_t address, ConstBytes input) override;
    bool verifyIdentity(std::string& error);
    const ProcessInfo& process() const { return process_; }
    std::uint64_t imageBase() const { return imageBase_; }
    std::uint64_t imageSize() const { return imageSize_; }
    const std::vector<MemoryMap>& maps() const { return maps_; }
    const std::string& lastError() const { return lastError_; }

  private:
    Ps4ProcessMemory(std::unique_ptr<DebugTransport> transport, ProcessInfo process, std::vector<MemoryMap> maps, std::uint64_t imageBase, std::uint64_t imageSize, std::array<std::uint8_t, 32> codeFingerprint);
    bool readable(std::uint64_t address, std::size_t size) const;

    std::unique_ptr<DebugTransport> transport_;
    ProcessInfo process_;
    std::vector<MemoryMap> maps_;
    std::uint64_t imageBase_{};
    std::uint64_t imageSize_{};
    std::array<std::uint8_t, 32> codeFingerprint_{};
    std::chrono::steady_clock::time_point nextIdentityCheck_{};
    std::string lastError_;
    bool invalid_{};
};

}
