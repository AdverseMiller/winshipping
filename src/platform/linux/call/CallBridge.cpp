#include "platform/linux/call/CallBridge.hpp"

#include "platform/linux/call/ReflectedFunctionResolver.hpp"
#include "platform/linux/memory/LinuxDirectMemory.hpp"

#include <memory>
#include <optional>
#include <utility>

namespace Winshipping::Linux::Call {

using Memory = Platform::Linux::LinuxDirectMemory;

namespace {

struct BridgeState {
    CallContext context;
    std::unique_ptr<Memory> memory;
    std::optional<ReflectedCallClient> client;
    std::optional<ReflectedCallRequest> resolved;

    void reset() {
        client.reset();
        memory.reset();
        resolved.reset();
    }

    bool matches(std::uint64_t object, std::uint64_t objectSlot, std::string_view ownerName, std::string_view functionName, std::size_t parameterSize) const {
        return resolved && resolved->object == object && resolved->expectedObjectSlot == objectSlot && std::string_view(resolved->ownerName) == ownerName && std::string_view(resolved->functionName) == functionName && resolved->parameters.size() == parameterSize;
    }

    CallResponse Execute(std::uint64_t object, std::string_view ownerName, std::string_view functionName, const std::vector<std::uint8_t>& parameters, std::uint64_t objectSlot, std::uint32_t timeoutMs) {
        CallResponse response{};
        if (context.pid <= 0 || !context.processStartTime || !context.imageBase || !context.world) { response.error = "game world is unavailable for reflected call"; return response; }
        if (!object || ownerName.empty() || functionName.empty() || parameters.size() > 1024 || !timeoutMs || timeoutMs > 5000) { response.error = "invalid reflected call request"; return response; }
        if (memory && (!memory->attached() || memory->startTime() != context.processStartTime)) reset();
        if (!memory) {
            memory = Memory::attach(context.pid, response.error);
            if (!memory) return response;
            if (memory->startTime() != context.processStartTime) { response.error = "game process changed before call"; reset(); return response; }
        }
        const bool cached = matches(object, objectSlot, ownerName, functionName, parameters.size());
        ReflectedCallRequest request = cached ? *resolved : ReflectedCallRequest{};
        request.imageBase = context.imageBase;
        request.object = object;
        request.expectedObjectSlot = objectSlot;
        request.expectedWorld = context.world;
        request.ownerName = ownerName;
        request.functionName = functionName;
        request.parameters = parameters;
        request.timeoutMs = timeoutMs;
        if (!cached) {
            if (!resolveReflectedFunction(*memory, request, response.error)) { resolved.reset(); return response; }
            resolved = request;
        }
        if (!client) {
            client = ReflectedCallClient::attach(context.pid, response.error);
            if (!client) { reset(); return response; }
        }
        response.success = client->invoke(*memory, request, response.result, response.error);
        if (!response.success) reset();
        return response;
    }
};

BridgeState& state() {
    static BridgeState instance;
    return instance;
}


}

namespace bridge {

void SetContext(CallContext context) {
    auto& current = state();
    if (context.pid == current.context.pid && context.processStartTime == current.context.processStartTime && context.imageBase == current.context.imageBase && context.world == current.context.world) return;
    current.reset();
    current.context = context;
}

CallResponse Execute(std::uint64_t object, std::string_view ownerName, std::string_view functionName, const std::vector<std::uint8_t>& parameters, std::uint64_t objectSlot, std::uint32_t timeoutMs) { return state().Execute(object, ownerName, functionName, parameters, objectSlot, timeoutMs); }

}

}
