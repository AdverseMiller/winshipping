#pragma once

#include <sys/types.h>

namespace Winshipping::Linux {

enum class AgentState { Unavailable, Connected, ProtocolError };
AgentState queryAgent(pid_t pid);
const char* agentStateName(AgentState state);

}
