#include "platform/linux/AgentClient.hpp"
#include "platform/linux/LinuxRuntime.hpp"

#include <charconv>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

namespace {

template <typename T> bool parseUnsigned(std::string_view input, T& output, int base = 10) {
    unsigned long long value{};
    const auto result = std::from_chars(input.data(), input.data() + input.size(), value, base);
    if (input.empty() || result.ec != std::errc{} || result.ptr != input.data() + input.size() || value > static_cast<unsigned long long>(std::numeric_limits<T>::max())) return false;
    output = static_cast<T>(value);
    return true;
}

void usage(const char* program) {
    std::cout << "usage: " << program << " [--pid PID] [--process-name NAME] [--window-title TITLE] [--window-id XID] [--overlay-only] [--debug] [--agent-status PID]\n";
    std::cout << "  --overlay-only   show the shared menu over an X11 window without attaching game memory\n";
    std::cout << "  --window-id XID  select an X11 window by decimal or 0x-prefixed hexadecimal ID\n";
    std::cout << "  --agent-status PID  query the in-game Linux agent without opening X11 or the mapper\n";
}

}

int main(int argc, char** argv) {
    Winshipping::Linux::RuntimeOptions options;
    pid_t agentStatusPid{};
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument{argv[index]};
        if (argument == "--help" || argument == "-h") { usage(argv[0]); return 0; }
        if (argument == "--overlay-only") { options.overlayOnly = true; continue; }
        if (argument == "--debug") { options.debug = true; continue; }
        if (index + 1 >= argc) { std::cerr << "missing value for " << argument << '\n'; return 2; }
        const std::string_view value{argv[++index]};
        if (argument == "--pid" || argument == "--agent-status") {
            unsigned parsed{};
            if (!parseUnsigned(value, parsed) || parsed == 0 || parsed > static_cast<unsigned>(std::numeric_limits<pid_t>::max())) { std::cerr << "invalid PID\n"; return 2; }
            if (argument == "--pid") options.pid = static_cast<pid_t>(parsed);
            else agentStatusPid = static_cast<pid_t>(parsed);
        } else if (argument == "--process-name") options.processName = value;
        else if (argument == "--window-title") options.windowTitle = value;
        else if (argument == "--window-id") {
            const bool hexadecimal = value.size() > 2 && value.substr(0, 2) == "0x";
            if (!parseUnsigned(hexadecimal ? value.substr(2) : value, options.window, hexadecimal ? 16 : 10) || options.window == 0) { std::cerr << "invalid X11 window ID\n"; return 2; }
        } else { std::cerr << "unknown option: " << argument << '\n'; usage(argv[0]); return 2; }
    }
    if (agentStatusPid) {
        const auto state = Winshipping::Linux::queryAgent(agentStatusPid);
        std::cout << "Linux agent PID " << agentStatusPid << ": " << Winshipping::Linux::agentStateName(state) << '\n';
        return state == Winshipping::Linux::AgentState::Connected ? 0 : 1;
    }
    if (options.processName.empty() || options.windowTitle.empty()) { std::cerr << "process name and window title must be nonempty\n"; return 2; }
    return Winshipping::Linux::run(options);
}
