#include "platform/linux/AgentClient.hpp"
#include "platform/linux/agent/Transport.hpp"
#include "platform/ps4/agent/CommandWire.hpp"

#include <sys/wait.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>

namespace {

namespace Wire = Winshipping::Ps4::Agent;

pid_t startChild(const char* library, const char* name) {
    const pid_t pid = fork();
    if (pid != 0) return pid;
    setenv("LD_PRELOAD", library, 1);
    execl("/bin/sleep", name, "5", static_cast<char*>(nullptr));
    _exit(127);
}

bool waitForAgent(pid_t pid) {
    for (int attempt = 0; attempt < 40; ++attempt) {
        if (Winshipping::Linux::queryAgent(pid) == Winshipping::Linux::AgentState::Connected) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

bool unsupportedCallsStayInert(pid_t pid) {
    const int socket = Winshipping::Linux::Agent::connect(pid);
    if (socket < 0) return false;
    Wire::Command command{};
    command.call = Wire::CallId::Status;
    command.sequence = 1;
    Wire::Reply reply{};
    const bool valid = Winshipping::Linux::Agent::writeExact(socket, &command, sizeof(command)) && Winshipping::Linux::Agent::readExact(socket, &reply, sizeof(reply)) && Wire::validReply(command, reply) && reply.status == Wire::CallStatus::Unsupported;
    close(socket);
    return valid;
}

void stopChild(pid_t pid) {
    kill(pid, SIGTERM);
    int status{};
    waitpid(pid, &status, 0);
}

}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string library = std::string(argv[1]);
    const pid_t target = startChild(library.c_str(), "FortniteClient-Win64-Shipping.exe");
    if (target <= 0) return 2;
    const bool loaded = waitForAgent(target);
    const bool inert = loaded && unsupportedCallsStayInert(target);
    stopChild(target);
    const pid_t eosTarget = startChild(library.c_str(), "FortniteClient-Win64-Shipping_EAC_EOS.exe");
    if (eosTarget <= 0) return 2;
    const bool eosLoaded = waitForAgent(eosTarget);
    stopChild(eosTarget);
    const pid_t fullPathTarget = startChild(library.c_str(), "/tmp/FortniteClient-Win64-Shipping.exe");
    if (fullPathTarget <= 0) return 2;
    const bool fullPathLoaded = waitForAgent(fullPathTarget);
    stopChild(fullPathTarget);
    const pid_t unrelated = startChild(library.c_str(), "unrelated-process");
    if (unrelated <= 0) return 2;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const bool isolated = Winshipping::Linux::queryAgent(unrelated) == Winshipping::Linux::AgentState::Unavailable;
    stopChild(unrelated);
    if (!loaded || !eosLoaded || !fullPathLoaded || !inert || !isolated) { std::cerr << "Linux agent test failed: loaded=" << loaded << " eos=" << eosLoaded << " path=" << fullPathLoaded << " inert=" << inert << " isolated=" << isolated << '\n'; return 1; }
    std::cout << "Linux agent preload, ping, unsupported-call boundary, and target isolation passed\n";
    return 0;
}
