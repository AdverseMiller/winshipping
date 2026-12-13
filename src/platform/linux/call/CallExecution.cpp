#include "platform/linux/call/CallExecution.hpp"

#include "platform/linux/call/ReflectedFunctionResolver.hpp"
#include "platform/linux/memory/LinuxDirectMemory.hpp"

#include <memory>
#include <utility>

namespace Winshipping::Linux::Call {
namespace {

using Memory = Platform::Linux::LinuxDirectMemory;

struct ExecutionState {
    pid_t pid{};
    std::uint64_t imageBase{};
    std::unique_ptr<Memory> memory;

    void reset() {
        memory.reset();
        pid = 0;
        imageBase = 0;
    }

    CallResponse execute(const CallTask& task) {
        CallResponse response{};
        if (pid != task.pid || imageBase != task.imageBase || (memory && !memory->attached())) reset();
        if (!memory) {
            memory = Memory::attach(task.pid, response.error);
            if (!memory) return response;
            pid = task.pid;
            imageBase = task.imageBase;
        }
        if (memory->startTime() != task.processStartTime) { response.error = "game process changed since call submission"; reset(); return response; }
        ReflectedCallRequest request{};
        request.imageBase = task.imageBase;
        request.object = task.object;
        request.expectedObjectSlot = task.expectedObjectSlot;
        request.expectedWorld = task.expectedWorld;
        request.ownerName = task.ownerName;
        request.functionName = task.functionName;
        request.parameters = task.parameters;
        request.timeoutMs = task.timeoutMs;
        if (!resolveReflectedFunction(*memory, request, response.error)) return response;
        auto client = ReflectedCallClient::attach(task.pid, response.error);
        if (!client) { reset(); return response; }
        response.success = client->invoke(*memory, request, response.result, response.error);
        if (!response.success) reset();
        return response;
    }
};

}

CallExecutor makeExternalCallExecutor() {
    auto state = std::make_shared<ExecutionState>();
    return [state](const CallTask& task) { return state->execute(task); };
}

}
