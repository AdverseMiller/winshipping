#include "platform/linux/call/CallPreflight.hpp"
#include "platform/linux/call/ReflectedCallClient.hpp"
#include "platform/linux/call/ReflectedFunctionResolver.hpp"
#include "platform/linux/memory/LinuxDirectMemory.hpp"

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

namespace {

using Winshipping::Linux::Call::PropertyExpectation;
using Winshipping::Linux::Call::ReflectedCallRequest;

bool number(const std::string& input, std::uint64_t& output) {
    char* end{};
    errno = 0;
    const unsigned long long value = std::strtoull(input.c_str(), &end, 0);
    if (errno || end == input.c_str() || *end) return false;
    output = value;
    return true;
}

bool hexBytes(std::string_view input, std::vector<std::uint8_t>& output) {
    if (input == "-") return true;
    if (input.size() & 1U) return false;
    output.reserve(input.size() / 2);
    for (std::size_t index = 0; index < input.size(); index += 2) {
        const auto nibble = [](char character) -> int {
            if (character >= '0' && character <= '9') return character - '0';
            if (character >= 'a' && character <= 'f') return character - 'a' + 10;
            if (character >= 'A' && character <= 'F') return character - 'A' + 10;
            return -1;
        };
        const int high = nibble(input[index]);
        const int low = nibble(input[index + 1]);
        if (high < 0 || low < 0) return false;
        output.push_back(static_cast<std::uint8_t>((high << 4) | low));
    }
    return true;
}

bool properties(std::string_view input, std::vector<PropertyExpectation>& output) {
    if (input == "-") return true;
    while (!input.empty()) {
        const auto comma = input.find(',');
        const auto part = input.substr(0, comma);
        const auto first = part.find(':');
        const auto second = first == std::string_view::npos ? first : part.find(':', first + 1);
        std::uint64_t offset{};
        std::uint64_t size{};
        std::uint64_t fieldClass{};
        if (first == std::string_view::npos || second == std::string_view::npos || !number(std::string(part.substr(0, first)), offset) || !number(std::string(part.substr(first + 1, second - first - 1)), size) || !number(std::string(part.substr(second + 1)), fieldClass) || offset > UINT32_MAX || size > UINT32_MAX) return false;
        output.push_back(PropertyExpectation{fieldClass, static_cast<std::uint32_t>(offset), static_cast<std::uint32_t>(size)});
        if (comma == std::string_view::npos) break;
        input.remove_prefix(comma + 1);
    }
    return output.size() <= 3;
}

void usage(const char* program) {
    std::cerr << "usage: " << program << " {preflight|call} PID BASE OBJECT FUNCTION OWNER NAME_TOKEN NATIVE_THUNK OWNER_NAME FUNCTION_NAME PROPERTIES PARAM_HEX PROCESS_EVENT [WORLD] [OBJECT_SLOT]\n";
    std::cerr << "       " << program << " {preflight-name|call-name} PID BASE OBJECT OWNER_NAME FUNCTION_NAME PARAM_HEX [WORLD] [OBJECT_SLOT]\n";
    std::cerr << "       " << program << " {status|retry}\n";
    std::cerr << "  PROPERTIES: offset:size:field-class[,offset:size:field-class...] or -\n";
    std::cerr << "  PARAM_HEX: contiguous parameter bytes in memory order, or - for none\n";
    std::cerr << "  OBJECT_SLOT: readable nonexecutable pointer slot holding OBJECT; inferred for the local controller root\n";
}

void printStatus(const Winshipping::Linux::Call::CallDeviceSnapshot& status) {
    std::cout << "stage=" << Winshipping::Linux::Call::callStageName(status.stage) << "(" << status.stage << ") tid=" << status.tid << " status=" << status.status << " capture_checks=" << status.captureChecks << " restore_checks=" << status.restoreChecks << " samples=" << status.sampleCount << " last_rip=0x" << std::hex << status.lastRip << " last_sp=0x" << status.lastSp << std::dec;
    if (status.completedNs > status.entryHitNs) std::cout << " full_pause_ns=" << status.completedNs - status.entryHitNs;
    std::cout << '\n';
}

void printHex(const std::vector<std::uint8_t>& bytes) {
    std::cout << std::hex << std::setfill('0');
    for (std::uint8_t byte : bytes) std::cout << std::setw(2) << static_cast<unsigned>(byte);
    std::cout << std::dec << '\n';
}

void printPlan(pid_t pid, const Winshipping::Linux::Call::CallPlan& plan, std::size_t parameterSize) {
    std::cout << "preflight pid=" << pid << " tid=" << plan.tid << " world=0x" << std::hex << plan.world << " manager=0x" << plan.timerManager << " controller=0x" << plan.controller << " entry=0x" << plan.processEvent << std::dec << " parameters=" << parameterSize << '\n';
}

}

int main(int argc, char** argv) {
    using Clock = std::chrono::steady_clock;
    if (argc == 2 && (std::string_view(argv[1]) == "status" || std::string_view(argv[1]) == "retry")) {
        Winshipping::Linux::Call::CallDeviceSnapshot snapshot{};
        std::string error;
        const bool ok = std::string_view(argv[1]) == "status" ? Winshipping::Linux::Call::readCallDeviceStatus(snapshot, error) : Winshipping::Linux::Call::retryStalledCall(snapshot, error);
        if (!ok) { std::cerr << error << '\n'; return 1; }
        printStatus(snapshot);
        return 0;
    }
    if (argc < 2) { usage(argv[0]); return 2; }
    const std::string_view mode = argv[1];
    const bool named = mode == "preflight-name" || mode == "call-name";
    const bool manual = mode == "preflight" || mode == "call";
    if ((!named && !manual) || (named && (argc < 8 || argc > 10)) || (manual && (argc < 14 || argc > 16))) { usage(argv[0]); return 2; }
    ReflectedCallRequest request{};
    std::uint64_t pidValue{};
    if (named) {
        if (!number(argv[2], pidValue) || !number(argv[3], request.imageBase) || !number(argv[4], request.object) || !hexBytes(argv[7], request.parameters)) { usage(argv[0]); return 2; }
        request.ownerName = argv[5];
        request.functionName = argv[6];
        if (argc >= 9 && !number(argv[8], request.expectedWorld)) { usage(argv[0]); return 2; }
        if (argc == 10 && !number(argv[9], request.expectedObjectSlot)) { usage(argv[0]); return 2; }
    } else {
        std::uint64_t values[7]{};
        for (unsigned index = 0; index < 7; ++index) {
            if (!number(argv[index + 2], values[index])) { usage(argv[0]); return 2; }
        }
        if (values[5] > UINT32_MAX) { usage(argv[0]); return 2; }
        pidValue = values[0];
        request.imageBase = values[1];
        request.object = values[2];
        request.function = values[3];
        request.functionOwner = values[4];
        request.functionNameToken = static_cast<std::uint32_t>(values[5]);
        request.expectedNativeThunk = values[6];
        request.ownerName = argv[9];
        request.functionName = argv[10];
        if (!properties(argv[11], request.properties) || !hexBytes(argv[12], request.parameters) || !number(argv[13], request.expectedProcessEvent)) { usage(argv[0]); return 2; }
        if (argc >= 15 && !number(argv[14], request.expectedWorld)) { usage(argv[0]); return 2; }
        if (argc == 16 && !number(argv[15], request.expectedObjectSlot)) { usage(argv[0]); return 2; }
    }
    if (pidValue == 0 || pidValue > static_cast<std::uint64_t>(std::numeric_limits<pid_t>::max())) { usage(argv[0]); return 2; }
    const pid_t pid = static_cast<pid_t>(pidValue);
    std::string error;
    auto memory = Winshipping::Platform::Linux::LinuxDirectMemory::attach(pid, error);
    if (!memory) { std::cerr << error << '\n'; return 1; }
    std::uint64_t resolveNs{};
    if (named) {
        const auto resolveStart = Clock::now();
        if (!Winshipping::Linux::Call::resolveReflectedFunction(*memory, request, error)) { std::cerr << "resolve: " << error << '\n'; return 1; }
        resolveNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - resolveStart).count();
        std::cout << "resolved function=0x" << std::hex << request.function << " owner=0x" << request.functionOwner << " token=0x" << request.functionNameToken << " thunk=0x" << request.expectedNativeThunk << " process_event=0x" << request.expectedProcessEvent << " object_slot=0x" << request.expectedObjectSlot << std::dec << " fields=" << request.properties.size() << '\n';
    }
    if (mode == "preflight" || mode == "preflight-name") {
        Winshipping::Linux::Call::TaskContext context{};
        const auto contextStart = Clock::now();
        if (!Winshipping::Linux::Call::readTaskContext(pid, context, error)) { std::cerr << error << '\n'; return 1; }
        const auto contextNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - contextStart).count();
        Winshipping::Linux::Call::CallPlan plan{};
        const auto preflightStart = Clock::now();
        if (!Winshipping::Linux::Call::preflightReflectedCall(*memory, context, request, plan, error)) { std::cerr << "preflight: " << error << '\n'; return 1; }
        const auto preflightNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - preflightStart).count();
        printPlan(pid, plan, request.parameters.size());
        if (named) std::cout << "resolve_ns=" << resolveNs << ' ';
        std::cout << "context_ns=" << contextNs << " preflight_ns=" << preflightNs << '\n';
        return 0;
    }
    const auto attachStart = Clock::now();
    auto client = Winshipping::Linux::Call::ReflectedCallClient::attach(pid, error);
    if (!client) { std::cerr << error << '\n'; return 1; }
    const auto attachNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - attachStart).count();
    Winshipping::Linux::Call::ReflectedCallResult result{};
    if (!client->invoke(*memory, request, result, error)) {
        std::cerr << error << " stage=" << result.stage << " driver_status=" << result.driverStatus << " context_ns=" << result.contextNs << " preflight_ns=" << result.preflightNs << " ioctl_wall_ns=" << result.ioctlWallNs << '\n';
        if (result.recoveryStatus) printStatus(*result.recoveryStatus);
        return 1;
    }
    printPlan(pid, result.plan, request.parameters.size());
    if (named) std::cout << "resolve_ns=" << resolveNs << ' ';
    std::cout << "attach_ns=" << attachNs << " context_ns=" << result.contextNs << " preflight_ns=" << result.preflightNs << " ioctl_wall_ns=" << result.ioctlWallNs << '\n';
    std::cout << "call status=" << result.driverStatus << " stage=" << result.stage << " injection_ns=" << result.injectedNs << " completed_ns=" << result.completedNs;
    if (result.completedNs > result.entryHitNs) std::cout << " full_pause_ns=" << result.completedNs - result.entryHitNs;
    std::cout << " output_hex=";
    printHex(result.parameters);
    return 0;
}
