#pragma once

#include "platform/linux/call/ReflectedCallClient.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Winshipping::Linux::Call {

struct CallContext {
    pid_t pid{};
    std::uint64_t processStartTime{};
    std::uint64_t imageBase{};
    std::uint64_t world{};
};

struct CallRequest {
    std::uint64_t object{};
    std::uint64_t objectSlot{};
    std::string ownerName;
    std::string functionName;
    std::vector<std::uint8_t> parameters;
    std::uint32_t timeoutMs{2000};
};

struct CallResponse {
    bool success{};
    std::string error;
    ReflectedCallResult result;
};

class CallBridge {
  public:
    CallBridge();
    CallBridge(const CallBridge&) = delete;
    CallBridge& operator=(const CallBridge&) = delete;
    ~CallBridge();

    void setContext(CallContext context);
    CallResponse Execute(const CallRequest& request);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
