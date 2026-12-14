#pragma once

#include "platform/ps4/agent/CommandWire.hpp"

namespace Winshipping::Ps4::Agent {

enum class MacInstallOrigin { ModuleStart, PluginLoad };

bool macHookTitleAllowed();
bool macHookCanUnload();
bool macHookEbootActive();
void startMacHook();
std::int32_t installEbootMacHookSynchronously(MacInstallOrigin origin);
void tickMacHook();
MacStatus macHookStatus();
int stopMacHook();

}
