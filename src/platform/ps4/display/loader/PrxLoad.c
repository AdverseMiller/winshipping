#include <stddef.h>
#include <stdint.h>
#include "../../GoldhenCommand.h"

#ifndef WINSHIPPING_EXPECTED_SOURCE_PID
#error Set WINSHIPPING_EXPECTED_SOURCE_PID to the inspected source process PID
#endif

#if WINSHIPPING_EXPECTED_SOURCE_PID <= 0
#error WINSHIPPING_EXPECTED_SOURCE_PID must be positive
#endif

enum { GoldhenVersionCommand = 0, GoldhenPrxLoadCommand = 6, GoldhenSdkVersion = 0x00000100 };

typedef int (*DebugOutFn)(int, const char *, ...);

struct GoldhenPrxLoad {
    char processName[32];
    char prxPath[100];
    uint64_t result;
} __attribute__((packed));

_Static_assert(sizeof(struct GoldhenPrxLoad) == 140, "GoldHEN PRX load ABI changed");
_Static_assert(offsetof(struct GoldhenPrxLoad, result) == 132, "GoldHEN PRX load result offset changed");

static const char TargetProcess[] = "SceShellUI";
static const char StagedPrxPath[] = "/data/GoldHEN/plugins/winshipping-shellui-probe.prx";

_Static_assert(sizeof(TargetProcess) <= sizeof(((struct GoldhenPrxLoad *)0)->processName), "GoldHEN process name does not fit");
_Static_assert(sizeof(StagedPrxPath) <= sizeof(((struct GoldhenPrxLoad *)0)->prxPath), "GoldHEN PRX path does not fit");

static long ps4_syscall0(long number) {
    long result;
    __asm__ volatile("syscall" : "=a"(result) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
    return result;
}

static long ps4_syscall3(long number, uintptr_t first, uintptr_t second, uintptr_t third) {
    long result;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    uintptr_t returnedThird = third;
    __asm__ volatile("syscall" : "=a"(result), "+D"(returnedFirst), "+S"(returnedSecond), "+d"(returnedThird) : "a"(number) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    return result;
}

static void copy_fixed(char *destination, size_t capacity, const char *source) {
    size_t index = 0;
    while (index + 1 < capacity && source[index]) { destination[index] = source[index]; ++index; }
    destination[index] = '\0';
}

static int modules[512];

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    const long sourcePid = ps4_syscall0(20);
    if (sourcePid != WINSHIPPING_EXPECTED_SOURCE_PID) return NULL;
    size_t moduleCount = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, sizeof(modules) / sizeof(modules[0]), (uintptr_t)&moduleCount) != 0 || moduleCount >= sizeof(modules) / sizeof(modules[0])) return NULL;
    DebugOutFn debugOut = NULL;
    for (size_t index = 0; index < moduleCount; ++index) {
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&debugOut) == 0 && debugOut) break;
        debugOut = NULL;
    }
    if (!debugOut) return NULL;
    unsigned char failed = 0;
    const long version = winshipping_goldhen_command_raw(GoldhenVersionCommand, 0, &failed);
    if (failed || version != GoldhenSdkVersion) { debugOut(0, "winshipping ShellUI PRX loader: GoldHEN SDK version gate failed pid=%ld version=0x%lx carry=%u\n", sourcePid, version, (unsigned)failed); return NULL; }
    struct GoldhenPrxLoad request = {0};
    copy_fixed(request.processName, sizeof(request.processName), TargetProcess);
    copy_fixed(request.prxPath, sizeof(request.prxPath), StagedPrxPath);
    const long status = winshipping_goldhen_command_raw(GoldhenPrxLoadCommand, (uintptr_t)&request, &failed);
    debugOut(0, "winshipping ShellUI PRX loader: source_pid=%ld target=SceShellUI syscall_status=%ld carry=%u prx_result=0x%llx\n", sourcePid, status, (unsigned)failed, (unsigned long long)request.result);
    return NULL;
}
