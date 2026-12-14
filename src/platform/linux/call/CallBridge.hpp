#pragma once

#include "platform/linux/call/ReflectedCallClient.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Winshipping::Linux::Call {

struct CallContext {
    pid_t pid{};
    std::uint64_t processStartTime{};
    std::uint64_t imageBase{};
    std::uint64_t world{};
};

struct CallResponse {
    bool success{};
    std::string error;
    ReflectedCallResult result;
};

namespace bridge {

void SetContext(CallContext context);
CallResponse Execute(std::uint64_t object, std::string_view ownerName, std::string_view functionName, const std::vector<std::uint8_t>& parameters, std::uint64_t objectSlot = 0, std::uint32_t timeoutMs = 2000);

}

}
