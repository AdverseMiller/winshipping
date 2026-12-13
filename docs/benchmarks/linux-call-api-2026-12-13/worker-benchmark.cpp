#include "platform/linux/Offsets.hpp"
#include "platform/linux/call/CallBridge.hpp"
#include "platform/linux/call/CallExecution.hpp"
#include "platform/linux/call/CallPreflight.hpp"
#include "platform/linux/call/CallProtocol.h"
#include "platform/linux/call/ReflectedFunctionResolver.hpp"
#include "platform/linux/memory/LinuxDirectMemory.hpp"

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

using Winshipping::Linux::Call::CallBridge;
using Winshipping::Linux::Call::CallPlan;
using Winshipping::Linux::Call::ReflectedCallRequest;
using Winshipping::Linux::Call::TaskContext;
using Winshipping::Platform::Linux::LinuxDirectMemory;

struct PointerArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

bool number(const char* input, std::uint64_t& output) {
    char* end{};
    errno = 0;
    const auto value = std::strtoull(input, &end, 0);
    if (errno || end == input || *end) return false;
    output = value;
    return true;
}

template <typename T> bool read(ProcessMemory& memory, std::uint64_t address, T& value) {
    return memory.read(address, MutableBytes(reinterpret_cast<std::uint8_t*>(&value), sizeof(value))) == 0;
}

bool controllerForWorld(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t& world, std::uint64_t& controller) {
    std::uint64_t engine{};
    std::uint64_t viewport{};
    std::uint64_t gameInstance{};
    PointerArray localPlayers{};
    if (!read(memory, imageBase + Offsets::GEngine, engine) || !read(memory, engine + Offsets::GameViewport, viewport) || !read(memory, viewport + Offsets::ViewportWorld, world) || !read(memory, world + Offsets::WorldOwningGameInstance, gameInstance) || !read(memory, gameInstance + Offsets::GameInstanceLocalPlayers, localPlayers)) return false;
    if (!localPlayers.data || localPlayers.count < 1 || localPlayers.count > 4 || localPlayers.capacity < localPlayers.count) return false;
    for (std::int32_t index = 0; index < localPlayers.count; ++index) {
        std::uint64_t localPlayer{};
        if (!read(memory, localPlayers.data + static_cast<std::uint64_t>(index) * 8, localPlayer) || !localPlayer) continue;
        if (read(memory, localPlayer + Offsets::LocalPlayerPlayerController, controller) && controller) return true;
    }
    return false;
}

void printHex(const std::vector<std::uint8_t>& bytes) {
    std::cout << std::hex << std::setfill('0');
    for (const auto byte : bytes) std::cout << std::setw(2) << static_cast<unsigned>(byte);
    std::cout << std::dec << '\n';
}

}

int main(int argc, char** argv) {
    if (argc < 3 || argc > 5) { std::cerr << "usage: " << argv[0] << " PID BASE [EXPECTED_WORLD] [EXPECTED_CONTROLLER]\n"; return 2; }
    std::uint64_t pidValue{};
    std::uint64_t imageBase{};
    std::uint64_t expectedWorld{};
    std::uint64_t expectedController{};
    if (!number(argv[1], pidValue) || !number(argv[2], imageBase) || (argc >= 4 && !number(argv[3], expectedWorld)) || (argc == 5 && !number(argv[4], expectedController)) || !pidValue || pidValue > static_cast<std::uint64_t>(std::numeric_limits<pid_t>::max())) { std::cerr << "invalid PID or address\n"; return 2; }
    const auto pid = static_cast<pid_t>(pidValue);
    std::string error;
    auto memory = LinuxDirectMemory::attach(pid, error);
    if (!memory) { std::cerr << error << '\n'; return 1; }
    const std::uint64_t processStartTime = memory->startTime();
    std::uint64_t world{};
    std::uint64_t controller{};
    if (!controllerForWorld(*memory, imageBase, world, controller) || (expectedWorld && world != expectedWorld) || (expectedController && controller != expectedController)) { std::cerr << "live world or controller differs from expected lobby target\n"; return 1; }
    ReflectedCallRequest request{};
    request.imageBase = imageBase;
    request.object = controller;
    request.expectedWorld = world;
    request.ownerName = "Actor";
    request.functionName = "GetVelocity";
    request.parameters.resize(24);
    if (!Winshipping::Linux::Call::resolveReflectedFunction(*memory, request, error)) { std::cerr << "resolve: " << error << '\n'; return 1; }
    TaskContext taskContext{};
    if (!Winshipping::Linux::Call::readTaskContext(pid, taskContext, error) || taskContext.processStartTime != processStartTime) { std::cerr << "process identity: " << error << '\n'; return 1; }
    CallPlan plan{};
    if (!Winshipping::Linux::Call::preflightReflectedCall(*memory, taskContext, request, plan, error) || plan.controller != controller || plan.world != world) { std::cerr << "preflight: " << error << '\n'; return 1; }
    std::cout << "preflight pid=" << pid << " world=0x" << std::hex << world << " controller=0x" << controller << " function=0x" << request.function << std::dec << '\n';
    memory.reset();
    CallBridge bridge(Winshipping::Linux::Call::makeExternalCallExecutor());
    bridge.setContext({pid, processStartTime, imageBase, world});
    for (unsigned index = 0; index < 30; ++index) {
        std::uint64_t sequence{};
        const auto callStart = std::chrono::steady_clock::now();
        if (!bridge.submit(controller, 0, "Actor", "GetVelocity", std::vector<std::uint8_t>(24), sequence, error)) { std::cerr << "submit: " << error << '\n'; return 1; }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        std::optional<Winshipping::Linux::Call::CallResponse> response;
        while (std::chrono::steady_clock::now() < deadline && !(response = bridge.takeCompleted())) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (!response) { std::cerr << "worker response timed out\n"; return 1; }
        if (response->sequence != sequence || !response->success || response->result.stage != WS_CALL_DONE || response->result.driverStatus || response->result.parameters.size() != 24) { std::cerr << "worker call failed: " << response->error << " stage=" << response->result.stage << " status=" << response->result.driverStatus << '\n'; return 1; }
        const auto callWallNs = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - callStart).count();
        const auto& result = response->result;
        std::cout << "worker sequence=" << sequence << " stage=" << result.stage << " status=" << result.driverStatus << " call_wall_ns=" << callWallNs << " ioctl_wall_ns=" << result.ioctlWallNs;
        if (result.completedNs > result.entryHitNs) std::cout << " full_pause_ns=" << result.completedNs - result.entryHitNs;
        std::cout << " output_hex=";
        printHex(result.parameters);
    }
    return 0;
}
