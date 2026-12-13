#include "platform/linux/call/CallPreflight.hpp"

#include <charconv>
#include <fstream>
#include <sstream>
#include <string_view>
#include <utility>

namespace Winshipping::Linux::Call {
namespace {

bool parseUnsigned(std::string_view text, std::uint64_t& value, int base = 10) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value, base);
    return !text.empty() && result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

bool startTime(const std::string& path, std::uint64_t& value) {
    std::ifstream input(path);
    std::string line;
    if (!std::getline(input, line)) return false;
    const auto nameEnd = line.rfind(')');
    if (nameEnd == std::string::npos || nameEnd + 2 >= line.size()) return false;
    std::istringstream fields(line.substr(nameEnd + 2));
    std::string field;
    if (!(fields >> field) || field == "Z" || field == "X") return false;
    for (unsigned index = 4; index <= 22; ++index) if (!(fields >> field)) return false;
    return parseUnsigned(field, value);
}

bool threadGroup(const std::string& path, pid_t& group) {
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        if (line.rfind("Tgid:", 0) != 0) continue;
        const auto begin = line.find_first_not_of(" \t", 5);
        if (begin == std::string::npos) return false;
        std::uint64_t value{};
        if (!parseUnsigned(std::string_view(line).substr(begin), value) || value > 0x7fffffffU) return false;
        group = static_cast<pid_t>(value);
        return true;
    }
    return false;
}

bool readMappings(pid_t pid, std::vector<Mapping>& mappings) {
    std::ifstream input("/proc/" + std::to_string(pid) + "/maps");
    if (!input) return false;
    std::string line;
    while (std::getline(input, line)) {
        std::istringstream fields(line);
        std::string range;
        std::string permissions;
        if (!(fields >> range >> permissions) || permissions.size() < 3) return false;
        const auto separator = range.find('-');
        if (separator == std::string::npos) return false;
        std::uint64_t start{};
        std::uint64_t end{};
        if (!parseUnsigned(std::string_view(range).substr(0, separator), start, 16) || !parseUnsigned(std::string_view(range).substr(separator + 1), end, 16) || end <= start) return false;
        mappings.push_back(Mapping{start, end, permissions[0] == 'r', permissions[1] == 'w', permissions[2] == 'x'});
    }
    return !mappings.empty();
}

bool findPeStack(const std::vector<Mapping>& mappings, std::uint64_t& low, std::uint64_t& high) {
    unsigned matches{};
    for (std::size_t index = 1; index < mappings.size(); ++index) {
        const Mapping& guard = mappings[index - 1];
        const Mapping& candidate = mappings[index];
        if (candidate.start < 0x10000 || candidate.end > 0x200000 || candidate.end - candidate.start < 0x80000 || !candidate.readable || !candidate.writable || candidate.executable) continue;
        if (guard.end != candidate.start || guard.readable || guard.writable || guard.executable) continue;
        low = candidate.start;
        high = candidate.end;
        ++matches;
    }
    return matches == 1;
}

}

bool readTaskContext(pid_t pid, TaskContext& context, std::string& error) {
    error.clear();
    context = {};
    if (pid <= 0) { error = "invalid process ID"; return false; }
    const std::string root = "/proc/" + std::to_string(pid);
    if (!startTime(root + "/stat", context.processStartTime)) { error = "process start time unavailable"; return false; }
    const std::string taskRoot = root + "/task/" + std::to_string(pid);
    std::ifstream nameInput(taskRoot + "/comm");
    std::string name;
    pid_t group{};
    if (!std::getline(nameInput, name) || name != "GameThread" || !threadGroup(taskRoot + "/status", group) || group != pid || !startTime(taskRoot + "/stat", context.threadStartTime)) { error = "process leader is not the verified GameThread"; return false; }
    context.tid = pid;
    if (!readMappings(pid, context.mappings)) { error = "process mappings unavailable"; return false; }
    if (!findPeStack(context.mappings, context.stackLow, context.stackHigh)) { error = "unique guarded PE stack unavailable"; return false; }
    context.pid = pid;
    return true;
}

bool sameTaskIdentity(const TaskContext& context, std::string& error) {
    error.clear();
    if (context.pid <= 0 || context.tid != context.pid || !context.processStartTime || !context.threadStartTime) { error = "invalid cached GameThread identity"; return false; }
    const std::string root = "/proc/" + std::to_string(context.pid);
    const std::string taskRoot = root + "/task/" + std::to_string(context.tid);
    std::uint64_t processStart{};
    std::uint64_t threadStart{};
    pid_t group{};
    std::ifstream nameInput(taskRoot + "/comm");
    std::string name;
    if (!startTime(root + "/stat", processStart) || processStart != context.processStartTime || !std::getline(nameInput, name) || name != "GameThread" || !threadGroup(taskRoot + "/status", group) || group != context.pid || !startTime(taskRoot + "/stat", threadStart) || threadStart != context.threadStartTime) { error = "process or GameThread identity changed"; return false; }
    return true;
}

bool refreshTaskMappings(TaskContext& context, std::string& error) {
    error.clear();
    if (!sameTaskIdentity(context, error)) return false;
    std::vector<Mapping> mappings;
    std::uint64_t low{};
    std::uint64_t high{};
    if (!readMappings(context.pid, mappings) || !findPeStack(mappings, low, high)) { error = "current PE stack mappings unavailable"; return false; }
    context.mappings = std::move(mappings);
    context.stackLow = low;
    context.stackHigh = high;
    return true;
}

}
