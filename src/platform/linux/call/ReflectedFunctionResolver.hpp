#pragma once

#include "platform/linux/call/CallPreflight.hpp"

#include <string>

namespace Winshipping::Linux::Call {

// The caller supplies imageBase, object, ownerName, functionName, parameters, and optional expectedWorld.
// On success, the remaining call identity and property expectations come from the current target process.
bool resolveReflectedFunction(ProcessMemory& memory, ReflectedCallRequest& request, std::string& error);

}
