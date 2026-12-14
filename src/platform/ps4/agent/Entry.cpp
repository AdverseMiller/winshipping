#include "platform/ps4/agent/CannonAgent.hpp"
#include "platform/ps4/agent/MacHook.hpp"

#include <cstddef>
#include <cstdint>

#include <orbis/libkernel.h>

extern "C" {

__attribute__((visibility("default"))) const char* g_pluginName = "winshipping_headless_agent";
__attribute__((visibility("default"))) const char* g_pluginDesc = "Winshipping game-side Unreal call agent";
__attribute__((visibility("default"))) const char* g_pluginAuth = "Winshipping";
__attribute__((visibility("default"))) std::uint32_t g_pluginVersion = 0x00000100;

__attribute__((visibility("default"))) int plugin_load(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    sceKernelDebugOutText(0, "winshipping headless agent: plugin_load\n");
    const int result = Winshipping::Ps4::Agent::startAgent();
    if (result == 0) sceKernelDebugOutText(0, "winshipping headless agent: ready\n");
    else if (result == Winshipping::Ps4::Agent::AgentStartRetained) sceKernelDebugOutText(0, "winshipping headless agent: degraded; MAC hook retained\n");
    else sceKernelDebugOutText(0, "winshipping headless agent: guard or worker failed\n");
    return result < 0 ? result : 0;
}

__attribute__((visibility("default"))) int plugin_unload(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    return Winshipping::Ps4::Agent::stopAgent();
}

int module_start(std::size_t argc, const void* argv) {
    (void)argc;
    (void)argv;
    Winshipping::Ps4::Agent::startMacHook();
    if (!Winshipping::Ps4::Agent::macHookEbootActive()) (void)Winshipping::Ps4::Agent::installEbootMacHookSynchronously(Winshipping::Ps4::Agent::MacInstallOrigin::ModuleStart);
    return 0;
}

int module_stop(std::size_t argc, const void* argv) {
    (void)argc;
    (void)argv;
    return Winshipping::Ps4::Agent::stopAgent();
}

}
