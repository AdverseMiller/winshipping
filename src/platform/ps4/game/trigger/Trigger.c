#include <stddef.h>
#include <stdint.h>
#include "../../GoldhenCommand.h"

#error Retired ps4debug game trigger; use the reviewed single-PRX plugin route after its in-game renderer is complete

#ifndef WINSHIPPING_EXPECTED_GAME_PID
#error Set WINSHIPPING_EXPECTED_GAME_PID to the freshly inspected target PID
#endif
#ifndef WINSHIPPING_GAME_ACTION
#error Set WINSHIPPING_GAME_ACTION to one manual action
#endif

#define GOLDHEN_SDK_VERSION 0x00000100u
#define GAME_PRX_PATH "/data/winshipping_game_probe.prx"
#define BUILD_STRING_RVA 0xD4C119Cu
#define ACTION_LOAD 0
#define ACTION_SNAPSHOT 1
#define ACTION_SCENE_PROBE 2
#define ACTION_PAD_PROBE 3
#define ACTION_RUNTIME_START 4
#define ACTION_RUNTIME_STOP 5
#define ACTION_UNLOAD 6

#if WINSHIPPING_GAME_ACTION < ACTION_LOAD || WINSHIPPING_GAME_ACTION > ACTION_UNLOAD
#error Invalid WINSHIPPING_GAME_ACTION
#endif
#if WINSHIPPING_GAME_ACTION != ACTION_LOAD
#ifndef WINSHIPPING_EXPECTED_GAME_MODULE
#error Set WINSHIPPING_EXPECTED_GAME_MODULE to the handle reported by the load trigger
#endif
#ifndef WINSHIPPING_EXPECTED_GAME_MODULE_NAME
#error Set WINSHIPPING_EXPECTED_GAME_MODULE_NAME to the name reported by the load trigger
#endif
#endif

typedef int (*DebugOutFn)(int, const char *, ...);
typedef int (*ActionFn)(void);

typedef struct ProcInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
    char version[6];
    uint64_t baseAddress;
} __attribute__((packed)) ProcInfo;

typedef struct ProcRw {
    uint64_t address;
    void *data;
    uint64_t length;
    uint64_t writeFlags;
} __attribute__((packed)) ProcRw;

typedef struct ProcPrxLoad {
    char processName[32];
    char prxPath[100];
    uint64_t result;
} __attribute__((packed)) ProcPrxLoad;

typedef struct ProcPrxUnload {
    char processName[32];
    uint64_t module;
    uint64_t result;
} __attribute__((packed)) ProcPrxUnload;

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
_Static_assert(sizeof(ProcRw) == 32, "GoldHEN proc_rw ABI changed");
_Static_assert(sizeof(ProcPrxLoad) == 140, "GoldHEN proc_prx_load ABI changed");
_Static_assert(sizeof(ProcPrxUnload) == 48, "GoldHEN proc_prx_unload ABI changed");
_Static_assert(sizeof(ModuleInfo) == 0x160, "PS4 module_info ABI changed");
_Static_assert(sizeof(GAME_PRX_PATH) <= sizeof(((ProcPrxLoad *)0)->prxPath), "Game PRX path exceeds GoldHEN ABI");

static long ps4_syscall3(long number, uintptr_t first, uintptr_t second, uintptr_t third);

void *memset(void *destination, int value, size_t count) {
    volatile unsigned char *bytes = destination;
    for (size_t index = 0; index < count; ++index) bytes[index] = (unsigned char)value;
    return destination;
}

static int equals_literal(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static int is_probe_module_name(const char *name) {
    return equals_literal(name, "NativeSnapshotProbe", 32) || equals_literal(name, "NativeSnapshotProbe.prx", 32) || equals_literal(name, "winshipping_game_probe.prx", 32);
}

static const char *const exportNames[] = {
    "winshipping_snapshot_probe_run",
    "winshipping_scene_probe_run",
    "winshipping_pad_probe_run",
    "winshipping_runtime_start",
    "winshipping_runtime_stop"
};

static int checked_exports(int module, const ModuleInfo *loaded, uintptr_t *exports, DebugOutFn debugOut) {
    const uintptr_t codeBase = (uintptr_t)loaded->codeBase;
    const uintptr_t codeEnd = codeBase + loaded->codeSize;
    if (codeBase < 0x10000 || !loaded->codeSize || codeEnd <= codeBase) {
        debugOut(0, "winshipping game trigger: invalid module code range; no action\n");
        return 0;
    }
    for (size_t index = 0; index < sizeof(exportNames) / sizeof(exportNames[0]); ++index) {
        if (ps4_syscall3(591, module, (uintptr_t)exportNames[index], (uintptr_t)&exports[index]) != 0 || exports[index] < codeBase || exports[index] >= codeEnd) {
            debugOut(0, "winshipping game trigger: export %s missing or outside module code; no action\n", exportNames[index]);
            return 0;
        }
        for (size_t previous = 0; previous < index; ++previous) {
            if (exports[previous] == exports[index]) {
                debugOut(0, "winshipping game trigger: duplicate export address; no action\n");
                return 0;
            }
        }
    }
    return 1;
}

#if WINSHIPPING_GAME_ACTION == ACTION_LOAD || WINSHIPPING_GAME_ACTION == ACTION_UNLOAD
static void copy_literal(char *destination, size_t capacity, const char *source) {
    size_t index = 0;
    for (; index + 1 < capacity && source[index]; ++index) destination[index] = source[index];
    destination[index] = 0;
}
#endif

static long ps4_syscall0(long number) {
    long result;
    unsigned char failed;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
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

static long ps4_syscall3(long number, uintptr_t first, uintptr_t second, uintptr_t third) {
    long result;
    unsigned char failed;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    uintptr_t returnedThird = third;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(returnedFirst), "+S"(returnedSecond), "+d"(returnedThird) : "a"(number) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    return failed ? -1 : result;
}

static int modules[512];
#if WINSHIPPING_GAME_ACTION == ACTION_LOAD
static int afterModules[512];
#endif

static int checked_build(uint64_t baseAddress) {
    static const char expected[] = "++Fortnite+Release-43.11-CL-60687381";
    uint8_t actual[96] = {0};
    if (sizeof(expected) * 2 > sizeof(actual) || baseAddress < 0x10000 || baseAddress > UINT64_MAX - BUILD_STRING_RVA) return 0;
    ProcRw read = {.address = baseAddress + BUILD_STRING_RVA, .data = actual, .length = sizeof(actual), .writeFlags = 0};
    if (winshipping_goldhen_command(5, (uintptr_t)&read) != 0) return 0;
    for (size_t index = 0; index < sizeof(expected); ++index) {
        if (actual[index * 2] != (uint8_t)expected[index] || actual[index * 2 + 1] != 0) return 0;
    }
    return 1;
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    const long pid = ps4_syscall0(20);
    if (pid != WINSHIPPING_EXPECTED_GAME_PID || winshipping_goldhen_command(0, 0) != GOLDHEN_SDK_VERSION) return NULL;
    ProcInfo info = {0};
    if (winshipping_goldhen_command(4, (uintptr_t)&info) != 0 || info.pid != pid || !equals_literal(info.name, "eboot.bin", sizeof(info.name)) || !equals_literal(info.titleId, "CUSA07022", sizeof(info.titleId)) || !equals_literal(info.version, "05.28", sizeof(info.version))) return NULL;
    const size_t moduleCapacity = sizeof(modules) / sizeof(modules[0]);
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, moduleCapacity, (uintptr_t)&count) != 0 || count >= moduleCapacity) return NULL;
    DebugOutFn debugOut = NULL;
    int executableCount = 0;
#if WINSHIPPING_GAME_ACTION == ACTION_LOAD
    int existingProbe = 0;
#endif
    for (size_t index = 0; index < count; ++index) {
        DebugOutFn candidate = NULL;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&candidate) == 0 && candidate) {
            if (debugOut && debugOut != candidate) return NULL;
            debugOut = candidate;
        }
#if WINSHIPPING_GAME_ACTION == ACTION_LOAD
        for (size_t exportIndex = 0; exportIndex < sizeof(exportNames) / sizeof(exportNames[0]); ++exportIndex) {
            uintptr_t probeExport = 0;
            if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)exportNames[exportIndex], (uintptr_t)&probeExport) == 0 && probeExport) existingProbe = 1;
        }
#endif
        ModuleInfo candidateInfo = {.size = sizeof(candidateInfo)};
        if (ps4_syscall2(593, (uintptr_t)modules[index], (uintptr_t)&candidateInfo) != 0) continue;
#if WINSHIPPING_GAME_ACTION == ACTION_LOAD
        if (is_probe_module_name(candidateInfo.name)) existingProbe = 1;
#endif
        if (!equals_literal(candidateInfo.name, "eboot.bin", sizeof(candidateInfo.name))) continue;
        if (++executableCount != 1 || (uintptr_t)candidateInfo.codeBase != info.baseAddress || !candidateInfo.codeSize) return NULL;
    }
    if (!debugOut || executableCount != 1 || !checked_build(info.baseAddress)) return NULL;
#if WINSHIPPING_GAME_ACTION == ACTION_LOAD
    if (existingProbe) {
        debugOut(0, "winshipping game trigger: probe already loaded or conflicting export present; refusing duplicate load\n");
        return NULL;
    }
    ProcPrxLoad load = {0};
    copy_literal(load.processName, sizeof(load.processName), "eboot.bin");
    copy_literal(load.prxPath, sizeof(load.prxPath), GAME_PRX_PATH);
    const long status = winshipping_goldhen_command(6, (uintptr_t)&load);
    if (status != 0 || load.result == 0 || load.result > INT32_MAX) {
        debugOut(0, "winshipping game trigger: PRX load failed status=%ld result=0x%llx\n", status, (unsigned long long)load.result);
        return NULL;
    }
    const size_t afterModuleCapacity = sizeof(afterModules) / sizeof(afterModules[0]);
    size_t afterCount = 0;
    if (ps4_syscall3(592, (uintptr_t)afterModules, afterModuleCapacity, (uintptr_t)&afterCount) != 0 || afterCount >= afterModuleCapacity) {
        debugOut(0, "winshipping game trigger: loaded module=%d but post-load module list is unavailable\n", (int)load.result);
        return NULL;
    }
    int matchingHandle = 0;
    for (size_t index = 0; index < afterCount; ++index) {
        if (afterModules[index] == (int)load.result) ++matchingHandle;
    }
    ModuleInfo loaded = {.size = sizeof(loaded)};
    if (matchingHandle != 1 || ps4_syscall2(593, (uintptr_t)load.result, (uintptr_t)&loaded) != 0 || !is_probe_module_name(loaded.name)) {
        debugOut(0, "winshipping game trigger: loaded module=%d name=%.32s but handle or module name is unverified; no action\n", (int)load.result, loaded.name);
        return NULL;
    }
    uintptr_t exports[sizeof(exportNames) / sizeof(exportNames[0])] = {0};
    if (!checked_exports((int)load.result, &loaded, exports, debugOut)) return NULL;
    debugOut(0, "winshipping game trigger: verified loaded module=%d name=%.32s pid=%ld title=%.16s package=%.6s build=43.11-CL-60687381; no export called\n", (int)load.result, loaded.name, pid, info.titleId, info.version);
#else
    int modulePresent = 0;
    for (size_t index = 0; index < count; ++index) {
        if (modules[index] == WINSHIPPING_EXPECTED_GAME_MODULE) modulePresent = 1;
    }
    if (!modulePresent) {
        debugOut(0, "winshipping game action: expected module handle is not loaded; no action\n");
        return NULL;
    }
    ModuleInfo loaded = {.size = sizeof(loaded)};
    if (ps4_syscall2(593, WINSHIPPING_EXPECTED_GAME_MODULE, (uintptr_t)&loaded) != 0 || !is_probe_module_name(loaded.name) || !equals_literal(loaded.name, WINSHIPPING_EXPECTED_GAME_MODULE_NAME, sizeof(loaded.name))) {
        debugOut(0, "winshipping game action: expected module name is unavailable or changed; no action\n");
        return NULL;
    }
    uintptr_t exports[sizeof(exportNames) / sizeof(exportNames[0])] = {0};
    if (!checked_exports(WINSHIPPING_EXPECTED_GAME_MODULE, &loaded, exports, debugOut)) return NULL;
#if WINSHIPPING_GAME_ACTION == ACTION_UNLOAD
    ProcPrxUnload unload = {0};
    copy_literal(unload.processName, sizeof(unload.processName), "eboot.bin");
    unload.module = WINSHIPPING_EXPECTED_GAME_MODULE;
    const long status = winshipping_goldhen_command(7, (uintptr_t)&unload);
    debugOut(0, "winshipping game action: manual unload module=%d syscall=%ld result=0x%llx\n", WINSHIPPING_EXPECTED_GAME_MODULE, status, (unsigned long long)unload.result);
#else
    const size_t actionIndex = WINSHIPPING_GAME_ACTION - 1;
    const int result = ((ActionFn)exports[actionIndex])();
    debugOut(0, "winshipping game action: manual %s module=%d result=%d\n", exportNames[actionIndex], WINSHIPPING_EXPECTED_GAME_MODULE, result);
#endif
#endif
    return NULL;
}
