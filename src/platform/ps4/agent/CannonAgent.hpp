#pragma once

#include "platform/ps4/agent/CommandWire.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Agent {

inline constexpr int AgentStartRetained = 1;

constexpr int agentStartFailureResult(int failure, bool canUnload) { return canUnload ? failure : AgentStartRetained; }

struct AgentStats {
    std::uint64_t magic{0x5753474147454e54ULL};
    std::uint64_t calls{};
    std::uint64_t executions{};
    std::uint64_t rejected{};
    std::uint64_t lastCallMicroseconds{};
    std::int32_t status{static_cast<std::int32_t>(CallStatus::Disconnected)};
    std::int32_t connected{};
    std::uint64_t acceptCalls{};
    std::uint64_t acceptedSockets{};
    std::uint64_t acceptErrors{};
    std::uint64_t timeoutErrors{};
    std::uint64_t commandsReceived{};
    std::uint64_t hookEntries{};
    std::uint64_t gameThreadDispatches{};
    std::uint64_t gameThreadTimeouts{};
};

int startAgent();
int stopAgent();

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Agent::AgentStats g_winshippingAgentStats;
