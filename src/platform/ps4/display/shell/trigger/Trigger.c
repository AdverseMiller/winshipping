#include <stddef.h>
#include <stdint.h>
#include "../../../GoldhenCommand.h"

#ifndef WINSHIPPING_EXPECTED_SHELL_PID
#error Set WINSHIPPING_EXPECTED_SHELL_PID to the inspected SceShellUI PID
#endif

#define SHELL_PROBE_PRX_PATH "/data/winshipping_shellui_probe.prx"
#define GOLDHEN_SDK_VERSION 0x00000100u

typedef int (*DebugOutFn)(int, const char *, ...);
typedef int (*EnqueueLogFn)(void);

typedef struct ProcInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
    char version[6];
    uint64_t baseAddress;
} __attribute__((packed)) ProcInfo;

typedef struct ProcPrxLoad {
    char processName[32];
    char prxPath[100];
    uint64_t result;
} __attribute__((packed)) ProcPrxLoad;

typedef struct ModuleInfo {
    size_t size;
    char name[32];
    char padding1[0xe0];
    void *codeBase;
    unsigned int codeSize;
    void *dataBase;
    unsigned int dataSize;
    char padding2[0x3c];
} ModuleInfo;

_Static_assert(sizeof(ProcInfo) == 202, "GoldHEN proc_info ABI changed");
_Static_assert(sizeof(ProcPrxLoad) == 140, "GoldHEN proc_prx_load ABI changed");
_Static_assert(sizeof(ModuleInfo) == 0x160, "PS4 module_info ABI changed");
_Static_assert(sizeof(SHELL_PROBE_PRX_PATH) <= sizeof(((ProcPrxLoad *)0)->prxPath), "ShellUI PRX path exceeds GoldHEN ABI");

static int equals_literal(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static int expected_probe_name(const char *name) {
    return equals_literal(name, "winshipping_shellui_probe", 32) || equals_literal(name, "winshipping_shellui_probe.prx", 32) || equals_literal(name, "ShellUiProbe", 32) || equals_literal(name, "ShellUiProbe.elf", 32) || equals_literal(name, "ShellUiProbe.prx", 32);
}

static void copy_literal(char *destination, size_t capacity, const char *source) {
    size_t index = 0;
    for (; index + 1 < capacity && source[index]; ++index) destination[index] = source[index];
    destination[index] = 0;
}

static long ps4_syscall0(long number) {
    long result;
    unsigned char failed;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
    return failed ? -1 : result;
}

static long ps4_syscall3(long number, uintptr_t first, uintptr_t second, uintptr_t third) {
    long result;
    unsigned char failed;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    uintptr_t returnedThird = third;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(returnedFirst), "+S"(returnedSecond), "+d"(returnedThird) : "a"(number) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    return failed ? -1 : result;
}

static long ps4_syscall2(long number, uintptr_t first, uintptr_t second) {
    long result;
    unsigned char failed;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(returnedFirst), "+S"(returnedSecond) : "a"(number) : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory", "cc");
    return failed ? -1 : result;
}

static int modules[512];
static int loadedModules[512];

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    const long pid = ps4_syscall0(20);
    if (pid != WINSHIPPING_EXPECTED_SHELL_PID) return NULL;
    if (winshipping_goldhen_command(0, 0) != GOLDHEN_SDK_VERSION) return NULL;
    ProcInfo info = {0};
    if (winshipping_goldhen_command(4, (uintptr_t)&info) != 0 || info.pid != pid || !equals_literal(info.name, "SceShellUI", sizeof(info.name)) || !equals_literal(info.titleId, "NPXS20001", sizeof(info.titleId))) return NULL;
    const size_t moduleCapacity = sizeof(modules) / sizeof(modules[0]);
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, moduleCapacity, (uintptr_t)&count) != 0 || count >= moduleCapacity) return NULL;
    DebugOutFn debugOut = NULL;
    int alreadyLoaded = 0;
    for (size_t index = 0; index < count; ++index) {
        DebugOutFn candidate = NULL;
        uintptr_t probeExport = 0;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"shell_probe_enqueue_log", (uintptr_t)&probeExport) == 0 && probeExport) alreadyLoaded = 1;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&candidate) != 0 || !candidate) continue;
        if (debugOut && debugOut != candidate) return NULL;
        debugOut = candidate;
    }
    if (!debugOut) return NULL;
    if (alreadyLoaded) {
        debugOut(0, "winshipping ShellUI trigger: probe already loaded; refusing duplicate load\n");
        return NULL;
    }
    ProcPrxLoad load = {0};
    copy_literal(load.processName, sizeof(load.processName), "SceShellUI");
    copy_literal(load.prxPath, sizeof(load.prxPath), SHELL_PROBE_PRX_PATH);
    const long status = winshipping_goldhen_command(6, (uintptr_t)&load);
    if (status != 0 || load.result == 0 || load.result > INT32_MAX) {
        debugOut(0, "winshipping ShellUI trigger: PRX load failed status=%ld result=0x%llx\n", status, (unsigned long long)load.result);
        return NULL;
    }
    const int module = (int)load.result;
    const size_t loadedModuleCapacity = sizeof(loadedModules) / sizeof(loadedModules[0]);
    size_t loadedCount = 0;
    if (ps4_syscall3(592, (uintptr_t)loadedModules, loadedModuleCapacity, (uintptr_t)&loadedCount) != 0 || loadedCount >= loadedModuleCapacity) {
        debugOut(0, "winshipping ShellUI trigger: cannot verify loaded module list; no callback\n");
        return NULL;
    }
    int matchingHandles = 0;
    int probeExports = 0;
    for (size_t index = 0; index < loadedCount; ++index) {
        if (loadedModules[index] == module) ++matchingHandles;
        uintptr_t probeExport = 0;
        if (ps4_syscall3(591, (uintptr_t)loadedModules[index], (uintptr_t)"shell_probe_enqueue_log", (uintptr_t)&probeExport) == 0 && probeExport) {
            if (loadedModules[index] != module) {
                debugOut(0, "winshipping ShellUI trigger: another probe appeared during load; no callback\n");
                return NULL;
            }
            ++probeExports;
        }
    }
    if (matchingHandles != 1 || probeExports != 1) {
        debugOut(0, "winshipping ShellUI trigger: loaded module handle or log export is ambiguous; no callback\n");
        return NULL;
    }
    ModuleInfo moduleInfo = {.size = sizeof(moduleInfo)};
    if (ps4_syscall2(593, (uintptr_t)module, (uintptr_t)&moduleInfo) != 0) {
        debugOut(0, "winshipping ShellUI trigger: loaded module=%d but module metadata is unavailable; no callback\n", module);
        return NULL;
    }
    debugOut(0, "winshipping ShellUI trigger: loaded module=%d name=%.32s version=%.6s\n", module, moduleInfo.name, info.version);
    const uintptr_t codeBase = (uintptr_t)moduleInfo.codeBase;
    const uintptr_t codeEnd = codeBase + moduleInfo.codeSize;
    if (!expected_probe_name(moduleInfo.name) || codeBase < 0x10000 || !moduleInfo.codeSize || codeEnd <= codeBase) {
        debugOut(0, "winshipping ShellUI trigger: unexpected module name or code range; no callback\n");
        return NULL;
    }
    static const char *const exportNames[] = {
        "shell_probe_enqueue_log",
        "shell_probe_enqueue_bitmap",
        "shell_probe_enqueue_hide_bitmap",
        "shell_probe_receiver_start",
        "shell_probe_receiver_stop",
        "shell_probe_inspect_context",
        "shell_probe_show_bitmap_on_ui_thread",
        "shell_probe_hide_bitmap_on_ui_thread",
        "shell_probe_show_raster_on_ui_thread"
    };
    uintptr_t exports[sizeof(exportNames) / sizeof(exportNames[0])] = {0};
    for (size_t index = 0; index < sizeof(exportNames) / sizeof(exportNames[0]); ++index) {
        if (ps4_syscall3(591, (uintptr_t)module, (uintptr_t)exportNames[index], (uintptr_t)&exports[index]) != 0 || exports[index] < codeBase || exports[index] >= codeEnd) {
            debugOut(0, "winshipping ShellUI trigger: export %s missing or outside module code; no callback\n", exportNames[index]);
            return NULL;
        }
        for (size_t previous = 0; previous < index; ++previous) {
            if (exports[previous] == exports[index]) {
                debugOut(0, "winshipping ShellUI trigger: duplicate export address; no callback\n");
                return NULL;
            }
        }
    }
    const int result = ((EnqueueLogFn)exports[0])();
    debugOut(0, "winshipping ShellUI trigger: called manual log callback once, module=%d result=%d\n", module, result);
    return NULL;
}
