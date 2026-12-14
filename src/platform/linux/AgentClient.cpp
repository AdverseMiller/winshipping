#include "platform/linux/AgentClient.hpp"

#include "platform/linux/agent/Transport.hpp"
#include "platform/ps4/agent/CommandWire.hpp"

#include <sys/socket.h>

#include <unistd.h>

namespace Winshipping::Linux {

AgentState queryAgent(pid_t pid) {
    if (pid <= 0) return AgentState::Unavailable;
    const int socket = Agent::connect(pid);
    if (socket < 0) return AgentState::Unavailable;
    ucred peer{};
    socklen_t length = sizeof(peer);
    if (getsockopt(socket, SOL_SOCKET, SO_PEERCRED, &peer, &length) || length != sizeof(peer) || peer.pid != pid) { close(socket); return AgentState::ProtocolError; }
    Ps4::Agent::Command command{};
    command.call = Ps4::Agent::CallId::Ping;
    command.sequence = 1;
    Ps4::Agent::Reply reply{};
    const bool valid = Agent::writeExact(socket, &command, sizeof(command)) && Agent::readExact(socket, &reply, sizeof(reply)) && Ps4::Agent::validReply(command, reply) && reply.status == Ps4::Agent::CallStatus::Ok;
    close(socket);
    return valid ? AgentState::Connected : AgentState::ProtocolError;
}

const char* agentStateName(AgentState state) {
    switch (state) {
        case AgentState::Unavailable: return "not loaded";
        case AgentState::Connected: return "connected (reflection unavailable)";
        case AgentState::ProtocolError: return "protocol error";
    }
    return "unknown";
}

}
