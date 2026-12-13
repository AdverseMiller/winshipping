#include "platform/linux/call/CallBridge.hpp"

#include "platform/linux/call/ReflectedFunctionResolver.hpp"
#include "platform/linux/memory/LinuxDirectMemory.hpp"

#include <optional>
#include <utility>

namespace Winshipping::Linux::Call {

using Memory = Platform::Linux::LinuxDirectMemory;

struct CallBridge::Impl {
    CallContext context;
    std::unique_ptr<Memory> memory;
    std::optional<ReflectedCallClient> client;
    std::optional<ReflectedCallRequest> resolved;

    void reset() {
        client.reset();
        memory.reset();
        resolved.reset();
    }

    bool matches(const CallRequest& input) const {
        return resolved && resolved->object == input.object && resolved->expectedObjectSlot == input.objectSlot && resolved->ownerName == input.ownerName && resolved->functionName == input.functionName && resolved->parameters.size() == input.parameters.size();
    }

    CallResponse Execute(const CallRequest& input) {
        CallResponse response{};
        if (context.pid <= 0 || !context.processStartTime || !context.imageBase || !context.world) { response.error = "game world is unavailable for reflected call"; return response; }
        if (!input.object || input.ownerName.empty() || input.functionName.empty() || input.parameters.size() > 1024 || !input.timeoutMs || input.timeoutMs > 5000) { response.error = "invalid reflected call request"; return response; }
        if (memory && (!memory->attached() || memory->startTime() != context.processStartTime)) reset();
        if (!memory) {
            memory = Memory::attach(context.pid, response.error);
            if (!memory) return response;
            if (memory->startTime() != context.processStartTime) { response.error = "game process changed before call"; reset(); return response; }
        }
        const bool cached = matches(input);
        ReflectedCallRequest request = cached ? *resolved : ReflectedCallRequest{};
        request.imageBase = context.imageBase;
        request.object = input.object;
        request.expectedObjectSlot = input.objectSlot;
        request.expectedWorld = context.world;
        request.ownerName = input.ownerName;
        request.functionName = input.functionName;
        request.parameters = input.parameters;
        request.timeoutMs = input.timeoutMs;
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

CallBridge::CallBridge() : impl_(std::make_unique<Impl>()) {}
CallBridge::~CallBridge() = default;

void CallBridge::setContext(CallContext context) {
    if (context.pid == impl_->context.pid && context.processStartTime == impl_->context.processStartTime && context.imageBase == impl_->context.imageBase && context.world == impl_->context.world) return;
    impl_->reset();
    impl_->context = context;
}

CallResponse CallBridge::Execute(const CallRequest& request) { return impl_->Execute(request); }

}
