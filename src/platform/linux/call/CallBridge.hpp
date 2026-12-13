#pragma once

#include "platform/linux/call/CallWorker.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Winshipping::Linux::Call {

struct CallContext {
    pid_t pid{};
    std::uint64_t processStartTime{};
    std::uint64_t imageBase{};
    std::uint64_t world{};
};

class CallBridge {
  public:
    explicit CallBridge(CallExecutor executor);

    void setContext(CallContext context);
    bool submit(std::uint64_t object, std::uint64_t objectSlot, std::string ownerName, std::string functionName, std::vector<std::uint8_t> parameters, std::uint64_t& sequence, std::string& error);
    std::optional<CallResponse> takeCompleted();
    bool ready() const;
    bool busy() const;

  private:
    CallContext context_;
    CallWorker worker_;
};

}
