#include "platform/ps4/agent/CannonAgent.hpp"
#include "platform/ps4/agent/MacHook.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

extern "C" int module_start(std::size_t, const void*);
extern "C" int plugin_load(int, const char*[]);
extern "C" int plugin_unload(int, const char*[]);

namespace {

enum class Event { StartMac, InstallModuleStart, InstallPluginLoad, StartAgent, StopAgent };

std::vector<Event> events;
int nextStartResult{};
bool ebootActive{};

}

extern "C" std::int32_t sceKernelDebugOutText(std::int32_t, const char*, ...) { return 0; }

namespace Winshipping::Ps4::Agent {

void startMacHook() { events.push_back(Event::StartMac); }

bool macHookEbootActive() { return ebootActive; }

std::int32_t installEbootMacHookSynchronously(MacInstallOrigin origin) {
    events.push_back(origin == MacInstallOrigin::ModuleStart ? Event::InstallModuleStart : Event::InstallPluginLoad);
    return 0;
}

int startAgent() { events.push_back(Event::StartAgent); return nextStartResult; }

int stopAgent() { events.push_back(Event::StopAgent); return 0; }

}

int main() {
    assert(module_start(0, nullptr) == 0);
    assert((events == std::vector<Event>{Event::StartMac, Event::InstallModuleStart}));
    events.clear();
    ebootActive = true;
    assert(module_start(0, nullptr) == 0);
    assert((events == std::vector<Event>{Event::StartMac}));
    events.clear();
    nextStartResult = Winshipping::Ps4::Agent::AgentStartRetained;
    assert(plugin_load(0, nullptr) == 0);
    assert((events == std::vector<Event>{Event::StartAgent}));
    events.clear();
    nextStartResult = -2;
    assert(plugin_load(0, nullptr) == -2);
    assert((events == std::vector<Event>{Event::StartAgent}));
    events.clear();
    assert(plugin_unload(0, nullptr) == 0);
    assert((events == std::vector<Event>{Event::StopAgent}));
    assert(Winshipping::Ps4::Agent::agentStartFailureResult(-1, false) == Winshipping::Ps4::Agent::AgentStartRetained);
    assert(Winshipping::Ps4::Agent::agentStartFailureResult(-2, false) == Winshipping::Ps4::Agent::AgentStartRetained);
    assert(Winshipping::Ps4::Agent::agentStartFailureResult(-3, false) == Winshipping::Ps4::Agent::AgentStartRetained);
    assert(Winshipping::Ps4::Agent::agentStartFailureResult(-1, true) == -1);
}
