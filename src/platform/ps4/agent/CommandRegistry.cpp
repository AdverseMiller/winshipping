#include "platform/ps4/agent/CommandRegistry.hpp"

namespace Winshipping::Ps4::Agent {

bool CommandRegistry::add(CallId id, CallHandler handler) {
    if (!handler || count_ == bindings_.size()) return false;
    for (std::size_t index = 0; index < count_; ++index) {
        if (bindings_[index].id == id) return false;
    }
    bindings_[count_++] = {id, handler};
    return true;
}

CallStatus CommandRegistry::dispatch(void* context, const Command& command, Reply& reply) const {
    reply = Reply{};
    reply.call = command.call;
    reply.sequence = command.sequence;
    for (std::size_t index = 0; index < count_; ++index) {
        if (bindings_[index].id == command.call) return reply.status = bindings_[index].handler(context, command, reply);
    }
    return reply.status = CallStatus::Unsupported;
}

}
