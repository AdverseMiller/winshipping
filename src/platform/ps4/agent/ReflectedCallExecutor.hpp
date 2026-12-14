#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/agent/CommandWire.hpp"

namespace Winshipping::Ps4::Agent {

using ProcessEvent = void (*)(void*, void*, void*);

CallStatus executeReflectedCall(ProcessMemory& memory, ReflectedCall& call, ProcessEvent processEvent);

}
