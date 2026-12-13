#include "platform/linux/call/CallBridge.hpp"

#include <utility>

namespace Winshipping::Linux::Call {

CallBridge::CallBridge(CallExecutor executor) : worker_(std::move(executor)) {}

void CallBridge::setContext(CallContext context) {
    if (context.pid == context_.pid && context.processStartTime == context_.processStartTime && context.imageBase == context_.imageBase && context.world == context_.world) return;
    worker_.invalidate();
    context_ = context;
}

bool CallBridge::submit(std::uint64_t object, std::uint64_t objectSlot, std::string ownerName, std::string functionName, std::vector<std::uint8_t> parameters, std::uint64_t& sequence, std::string& error) {
    if (!context_.pid || !context_.processStartTime || !context_.imageBase || !context_.world) { sequence = 0; error = "game world is unavailable for reflected call"; return false; }
    CallTask task{};
    task.pid = context_.pid;
    task.processStartTime = context_.processStartTime;
    task.imageBase = context_.imageBase;
    task.expectedWorld = context_.world;
    task.object = object;
    task.expectedObjectSlot = objectSlot;
    task.ownerName = std::move(ownerName);
    task.functionName = std::move(functionName);
    task.parameters = std::move(parameters);
    return worker_.submit(std::move(task), sequence, error);
}

std::optional<CallResponse> CallBridge::takeCompleted() { return worker_.takeCompleted(); }

bool CallBridge::ready() const { return worker_.ready(); }

bool CallBridge::busy() const { return worker_.busy(); }

}
