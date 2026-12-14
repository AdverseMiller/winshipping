#include <stddef.h>
#include <stdint.h>
#include "../../../GoldhenCommand.h"

#ifndef WINSHIPPING_EXPECTED_SHELL_PID
#error Set WINSHIPPING_EXPECTED_SHELL_PID to the freshly inspected SceShellUI PID
#endif
#ifndef WINSHIPPING_EXPECTED_SHELL_MODULE
#error Set WINSHIPPING_EXPECTED_SHELL_MODULE to the handle reported by the load trigger
#endif
#ifndef WINSHIPPING_EXPECTED_SHELL_MODULE_NAME
#error Set WINSHIPPING_EXPECTED_SHELL_MODULE_NAME to the name reported by the load trigger
#endif
#ifndef WINSHIPPING_SHELL_ACTION
#error Set WINSHIPPING_SHELL_ACTION to one manual action
#endif

#define GOLDHEN_SDK_VERSION 0x00000100u
#define ACTION_LOG 1
#define ACTION_BITMAP 2
#define ACTION_HIDE_BITMAP 3
#define ACTION_RECEIVER_START 4
#define ACTION_RECEIVER_STOP 5
#define ACTION_UNLOAD 6

#if WINSHIPPING_SHELL_ACTION < ACTION_LOG || WINSHIPPING_SHELL_ACTION > ACTION_UNLOAD
#error Invalid WINSHIPPING_SHELL_ACTION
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

typedef struct ProcPrxUnload {
    char processName[32];
    uint64_t module;
    uint64_t result;
} __attribute__((packed)) ProcPrxUnload;

_Static_assert(sizeof(ProcInfo) == 202, "GoldHEN proc_info ABI changed");
_Static_assert(sizeof(ModuleInfo) == 0x160, "PS4 module_info ABI changed");
_Static_assert(sizeof(ProcPrxUnload) == 48, "GoldHEN proc_prx_unload ABI changed");

static int equals_literal(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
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

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    const long pid = ps4_syscall0(20);
    if (pid != WINSHIPPING_EXPECTED_SHELL_PID || winshipping_goldhen_command(0, 0) != GOLDHEN_SDK_VERSION) return NULL;
    ProcInfo info = {0};
    if (winshipping_goldhen_command(4, (uintptr_t)&info) != 0 || info.pid != pid || !equals_literal(info.name, "SceShellUI", sizeof(info.name)) || !equals_literal(info.titleId, "NPXS20001", sizeof(info.titleId))) return NULL;
    const size_t moduleCapacity = sizeof(modules) / sizeof(modules[0]);
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, moduleCapacity, (uintptr_t)&count) != 0 || count >= moduleCapacity) return NULL;
    DebugOutFn debugOut = NULL;
    int modulePresent = 0;
    for (size_t index = 0; index < count; ++index) {
        if (modules[index] == WINSHIPPING_EXPECTED_SHELL_MODULE) modulePresent = 1;
        DebugOutFn candidate = NULL;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&candidate) != 0 || !candidate) continue;
        if (debugOut && debugOut != candidate) return NULL;
        debugOut = candidate;
    }
    if (!debugOut || !modulePresent) return NULL;
    ModuleInfo moduleInfo = {.size = sizeof(moduleInfo)};
    if (ps4_syscall2(593, WINSHIPPING_EXPECTED_SHELL_MODULE, (uintptr_t)&moduleInfo) != 0 || !equals_literal(moduleInfo.name, WINSHIPPING_EXPECTED_SHELL_MODULE_NAME, sizeof(moduleInfo.name))) {
        debugOut(0, "winshipping ShellUI action: expected module name unavailable or changed; no action\n");
        return NULL;
    }
    const uintptr_t codeBase = (uintptr_t)moduleInfo.codeBase;
    const uintptr_t codeEnd = codeBase + moduleInfo.codeSize;
    if (codeBase < 0x10000 || !moduleInfo.codeSize || codeEnd <= codeBase) {
        debugOut(0, "winshipping ShellUI action: module code range invalid; no action\n");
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
        if (ps4_syscall3(591, WINSHIPPING_EXPECTED_SHELL_MODULE, (uintptr_t)exportNames[index], (uintptr_t)&exports[index]) != 0 || exports[index] < codeBase || exports[index] >= codeEnd) {
            debugOut(0, "winshipping ShellUI action: export %s missing or outside module code; no action\n", exportNames[index]);
            return NULL;
        }
        for (size_t previous = 0; previous < index; ++previous) {
            if (exports[previous] == exports[index]) {
                debugOut(0, "winshipping ShellUI action: duplicate export address; no action\n");
                return NULL;
            }
        }
    }
    if (WINSHIPPING_SHELL_ACTION == ACTION_UNLOAD) {
        ProcPrxUnload unload = {0};
        copy_literal(unload.processName, sizeof(unload.processName), "SceShellUI");
        unload.module = WINSHIPPING_EXPECTED_SHELL_MODULE;
        const long status = winshipping_goldhen_command(7, (uintptr_t)&unload);
        debugOut(0, "winshipping ShellUI action: manual unload module=%d syscall=%ld result=0x%llx\n", WINSHIPPING_EXPECTED_SHELL_MODULE, status, (unsigned long long)unload.result);
        return NULL;
    }
    const size_t actionIndex = WINSHIPPING_SHELL_ACTION == ACTION_LOG ? 0 : WINSHIPPING_SHELL_ACTION == ACTION_BITMAP ? 1 : WINSHIPPING_SHELL_ACTION == ACTION_HIDE_BITMAP ? 2 : WINSHIPPING_SHELL_ACTION == ACTION_RECEIVER_START ? 3 : 4;
    const int result = ((ActionFn)exports[actionIndex])();
    debugOut(0, "winshipping ShellUI action: manual %s module=%d result=%d\n", exportNames[actionIndex], WINSHIPPING_EXPECTED_SHELL_MODULE, result);
    return NULL;
}
