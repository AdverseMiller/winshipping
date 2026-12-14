#include "platform/ps4/display/loader/ShellLoaderPolicy.hpp"

#include "platform/ps4/Offsets.hpp"

#include <orbis/libkernel.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

#include <GoldHEN.h>

extern "C" int* __error();

namespace {

constexpr char ShellProcess[] = "SceShellUI";
constexpr char ShellProbePath[] = "/Temp/winshipping-shellui-probe.prx";
int loadState;

void logLoadResult(const char* event, int status, int error, std::uint64_t result) {
    constexpr char Digits[] = "0123456789abcdef";
    char line[160];
    char* cursor = line;
    auto append = [&cursor](const char* value) {
        while (*value) *cursor++ = *value++;
    };
    auto appendHex = [&cursor](std::uint64_t value, unsigned int digits) {
        for (unsigned int index = digits; index > 0; --index) *cursor++ = Digits[(value >> ((index - 1) * 4)) & 0xf];
    };
    append("winshipping ShellUI loader: ");
    append(event);
    append(" status=0x");
    appendHex(static_cast<std::uint32_t>(status), 8);
    append(" errno=0x");
    appendHex(static_cast<std::uint32_t>(error), 8);
    append(" result=0x");
    appendHex(result, 16);
    append("\n");
    *cursor = '\0';
    sceKernelDebugOutText(0, line);
}

bool currentBuildMatches(const proc_info& process) {
    const std::uint64_t address = process.base_address + Offsets::BuildStringRva;
    void* regionBegin = nullptr;
    void* regionEnd = nullptr;
    std::int32_t protection = 0;
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(static_cast<std::uintptr_t>(address)), &regionBegin, &regionEnd, &protection) != 0) return false;
    const auto first = reinterpret_cast<std::uintptr_t>(regionBegin);
    const auto last = reinterpret_cast<std::uintptr_t>(regionEnd);
    if (first > address || last < address || last - address < Winshipping::Ps4::Display::expectedShellLoaderBuildBytes() || (protection & ORBIS_KERNEL_PROT_CPU_READ) == 0) return false;
    std::uint8_t bytes[(Offsets::BuildString.size() + 1) * 2] = {};
    proc_rw request{};
    request.address = address;
    request.data = bytes;
    request.length = sizeof(bytes);
    request.write_flags = 0;
    if (sys_sdk_cmd(GOLDHEN_SDK_CMD_PROCESS_RW, &request) != 0) return false;
    return Winshipping::Ps4::Display::expectedShellLoaderBuild(bytes, sizeof(bytes));
}

int loadShellProbe() {
    proc_info process{};
    if (sys_sdk_cmd(GOLDHEN_SDK_CMD_PROCESS_INFO, &process) != 0) {
        sceKernelDebugOutText(0, "winshipping ShellUI loader: source process query failed\n");
        return -1;
    }
    const Winshipping::Ps4::Display::ShellLoaderIdentity identity{process.pid, process.name, sizeof(process.name), process.titleid, sizeof(process.titleid), process.contentid, sizeof(process.contentid), process.version, sizeof(process.version), process.base_address};
    if (!Winshipping::Ps4::Display::expectedShellLoaderIdentity(identity) || !currentBuildMatches(process)) {
        sceKernelDebugOutText(0, "winshipping ShellUI loader: exact target package or build guard failed\n");
        return -2;
    }
    static_assert(sizeof(ShellProcess) <= sizeof(proc_prx_load::process_name));
    static_assert(sizeof(ShellProbePath) <= sizeof(proc_prx_load::prx_path));
    proc_prx_load request{};
    std::memcpy(request.process_name, ShellProcess, sizeof(ShellProcess));
    std::memcpy(request.prx_path, ShellProbePath, sizeof(ShellProbePath));
    request.res = std::numeric_limits<std::uint64_t>::max();
    *__error() = 0;
    const int status = sys_sdk_cmd(GOLDHEN_SDK_CMD_PROCESS_PRX_LOAD, &request);
    const int error = *__error();
    if (status != 0 || request.res == 0 || request.res > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
        logLoadResult("command 6 failed", status, error, request.res);
        return -3;
    }
    logLoadResult("command 6 returned handle", status, error, request.res);
    return 0;
}

}

extern "C" {

const char* g_pluginName = "winshipping_shellui_loader";
const char* g_pluginDesc = "Exact-build target loader for ShellUI bitmap probe";
const char* g_pluginAuth = "Winshipping";
std::uint32_t g_pluginVersion = 0x00000100;

int module_start(std::size_t args, const void* argp) {
    (void)args;
    (void)argp;
    return 0;
}

int module_stop(std::size_t args, const void* argp) {
    (void)args;
    (void)argp;
    return 0;
}

int plugin_load(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    int expected = 0;
    if (!__atomic_compare_exchange_n(&loadState, &expected, 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return expected == 2 ? 0 : -4;
    const int result = loadShellProbe();
    __atomic_store_n(&loadState, result == 0 ? 2 : -1, __ATOMIC_RELEASE);
    return result;
}

int plugin_unload(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    return 0;
}

}
