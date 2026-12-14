#pragma once

#include "platform/ps4/agent/CommandWire.hpp"

#include <array>

namespace Winshipping::Ps4::Agent {

using CallHandler = CallStatus (*)(void*, const Command&, Reply&);

struct CallBinding {
    CallId id{};
    CallHandler handler{};
};

class CommandRegistry {
  public:
    bool add(CallId id, CallHandler handler);
    CallStatus dispatch(void* context, const Command& command, Reply& reply) const;

  private:
    std::array<CallBinding, 8> bindings_{};
    std::size_t count_{};
};

}
