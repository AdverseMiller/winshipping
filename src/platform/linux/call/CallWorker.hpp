#pragma once

#include "platform/linux/call/ReflectedCallClient.hpp"

#include <sys/types.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Linux::Call {

struct CallTask {
    pid_t pid{};
    std::uint64_t processStartTime{};
    std::uint64_t imageBase{};
    std::uint64_t expectedWorld{};
    std::uint64_t object{};
    std::uint64_t expectedObjectSlot{};
    std::uint32_t timeoutMs{2000};
    std::string ownerName;
    std::string functionName;
    std::vector<std::uint8_t> parameters;
};

struct CallResponse {
    std::uint64_t sequence{};
    bool success{};
    std::string error;
    ReflectedCallResult result;
};

using CallExecutor = std::function<CallResponse(const CallTask&)>;

class CallWorker {
  public:
    explicit CallWorker(CallExecutor executor);
    CallWorker(const CallWorker&) = delete;
    CallWorker& operator=(const CallWorker&) = delete;
    ~CallWorker();

    bool submit(CallTask task, std::uint64_t& sequence, std::string& error);
    std::optional<CallResponse> takeCompleted();
    bool ready() const;
    bool busy() const;
    void invalidate();

  private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}
