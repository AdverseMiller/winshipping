#include <stddef.h>
#include <stdint.h>
#include "../../GoldhenCommand.h"

#ifndef WINSHIPPING_EXPECTED_SHELL_PID
#error Set WINSHIPPING_EXPECTED_SHELL_PID to the inspected SceShellUI PID
#endif

typedef int (*DebugOutFn)(int, const char *, ...);

typedef struct ProcInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
    char version[6];
    uint64_t baseAddress;
} __attribute__((packed)) ProcInfo;

_Static_assert(sizeof(ProcInfo) == 202, "GoldHEN proc_info ABI changed");

static int equals_literal(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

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

static int modules[512];

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    const long pid = ps4_syscall0(20);
    if (pid != WINSHIPPING_EXPECTED_SHELL_PID) return NULL;
    ProcInfo info = {0};
    if (winshipping_goldhen_command(4, (uintptr_t)&info) != 0 || info.pid != pid || !equals_literal(info.name, "SceShellUI", sizeof(info.name)) || !equals_literal(info.titleId, "NPXS20001", sizeof(info.titleId))) return NULL;
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, sizeof(modules) / sizeof(modules[0]), (uintptr_t)&count) != 0 || count >= sizeof(modules) / sizeof(modules[0])) return NULL;
    DebugOutFn debugOut = NULL;
    int module = 0;
    for (size_t index = 0; index < count; ++index) {
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&debugOut) != 0 || !debugOut) continue;
        module = modules[index];
        break;
    }
    if (debugOut) debugOut(0, "winshipping ShellUI resolver: pid=%ld module=%d debugout=ready no_prx_load=1\n", pid, module);
    return NULL;
}
