#pragma once

#include "platform/linux/call/CallPreflight.hpp"
#include "platform/linux/call/CallDeviceRecovery.hpp"

#include <sys/types.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Linux::Call {

struct ReflectedCallResult {
    CallPlan plan{};
    std::int32_t driverStatus{};
    std::uint32_t stage{};
    std::uint64_t contextNs{};
    std::uint64_t preflightNs{};
    std::uint64_t ioctlWallNs{};
    std::uint64_t armedNs{};
    std::uint64_t entryHitNs{};
    std::uint64_t injectedNs{};
    std::uint64_t completedNs{};
    std::optional<CallDeviceSnapshot> recoveryStatus;
    std::vector<std::uint8_t> parameters;
};

class ReflectedCallClient {
  public:
    ReflectedCallClient(const ReflectedCallClient&) = delete;
    ReflectedCallClient& operator=(const ReflectedCallClient&) = delete;
    ReflectedCallClient(ReflectedCallClient&& other) noexcept;
    ReflectedCallClient& operator=(ReflectedCallClient&& other) noexcept;
    ~ReflectedCallClient();

    static std::optional<ReflectedCallClient> attach(pid_t pid, std::string& error);
    bool invoke(ProcessMemory& memory, const ReflectedCallRequest& request, ReflectedCallResult& result, std::string& error);

  private:
    ReflectedCallClient(TaskContext context, int device);
    TaskContext context_;
    int device_{-1};
};

}
