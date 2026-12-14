#include "../ShellLoadPolicy.h"
#include "../../../../GoldhenCommand.h"

#include <stddef.h>
#include <stdint.h>

#ifndef WINSHIPPING_EXPECTED_SHELL_PID
#error Set WINSHIPPING_EXPECTED_SHELL_PID to the current SceShellUI PID
#endif
#ifndef WINSHIPPING_EXPECTED_MODULE_RX_START
#error Set WINSHIPPING_EXPECTED_MODULE_RX_START to the current PRX RX map start
#endif
#ifndef WINSHIPPING_EXPECTED_MODULE_RX_END
#error Set WINSHIPPING_EXPECTED_MODULE_RX_END to the current PRX RX map end
#endif

#if WINSHIPPING_EXPECTED_SHELL_PID <= 0 || WINSHIPPING_EXPECTED_SHELL_PID > 2147483647
#error The expected ShellUI PID must be a positive 32-bit integer
#endif
#if WINSHIPPING_EXPECTED_MODULE_RX_START < 0x10000 || WINSHIPPING_EXPECTED_MODULE_RX_END <= WINSHIPPING_EXPECTED_MODULE_RX_START
#error The PRX RX map must be a valid nonempty range
#endif

enum { ModuleCapacity = 512 };

typedef struct ModuleInfo {
    size_t size;
    char name[256];
    void *codeBase;
    uint32_t codeSize;
    uint8_t trailing[0x160 - 0x114];
} ModuleInfo;

typedef struct ShellModuleQueryResult {
    uint64_t magic;
    uint64_t rxStart;
    uint64_t rxEnd;
    uint64_t identityAddress;
    int32_t status;
    int32_t moduleHandle;
    uint32_t matches;
    uint32_t moduleCount;
    uint64_t codeBase;
    uint32_t codeSize;
    int32_t infoStatus;
} ShellModuleQueryResult;

_Static_assert(sizeof(ModuleInfo) == 0x160, "PS4 module-info ABI changed");
_Static_assert(offsetof(ModuleInfo, codeBase) == 0x108 && offsetof(ModuleInfo, codeSize) == 0x110, "PS4 shared module-info code fields changed");
_Static_assert(sizeof(ShellModuleQueryResult) == 64, "ShellUI module-query result ABI changed");

__attribute__((visibility("default"))) ShellModuleQueryResult g_shellModuleQueryResult = {.magic = UINT64_C(0x57535148444c3031), .rxStart = WINSHIPPING_EXPECTED_MODULE_RX_START, .rxEnd = WINSHIPPING_EXPECTED_MODULE_RX_END};

static int modules[ModuleCapacity];

void *memset(void *destination, int value, size_t count) {
    volatile uint8_t *output = destination;
    for (size_t index = 0; index < count; ++index) output[index] = (uint8_t)value;
    return destination;
}

static long ps4_syscall0(long number) {
    long result;
    unsigned char carry;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
    return carry ? -1 : result;
}

static long ps4_syscall2(long number, uintptr_t first, uintptr_t second) {
    long result;
    unsigned char carry;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry), "+D"(returnedFirst), "+S"(returnedSecond) : "a"(number) : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory", "cc");
    return carry ? -1 : result;
}

static long ps4_syscall3(long number, uintptr_t first, uintptr_t second, uintptr_t third) {
    long result;
    unsigned char carry;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    uintptr_t returnedThird = third;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry), "+D"(returnedFirst), "+S"(returnedSecond), "+d"(returnedThird) : "a"(number) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    return carry ? -1 : result;
}

static int literal_matches(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static int shell_identity_matches(void) {
    if (ps4_syscall0(20) != WINSHIPPING_EXPECTED_SHELL_PID) return 0;
    ShellLoadSourceInfo info = {0};
    unsigned char carry = 0;
    const long status = winshipping_goldhen_command_raw(4, (uintptr_t)&info, &carry);
    return !carry && status == 0 && info.pid == WINSHIPPING_EXPECTED_SHELL_PID && literal_matches(info.name, "SceShellUI", sizeof(info.name)) && literal_matches(info.titleId, "NPXS20001", sizeof(info.titleId));
}

static int module_code_matches(int module, uintptr_t address) {
    ModuleInfo info = {0};
    info.size = sizeof(info);
    const long status = ps4_syscall2(593, (uintptr_t)module, (uintptr_t)&info);
    g_shellModuleQueryResult.infoStatus = (int32_t)status;
    g_shellModuleQueryResult.codeBase = (uintptr_t)info.codeBase;
    g_shellModuleQueryResult.codeSize = info.codeSize;
    const uintptr_t start = (uintptr_t)info.codeBase;
    const uint32_t size = info.codeSize;
    return status == 0 && start == WINSHIPPING_EXPECTED_MODULE_RX_START && size && start <= UINTPTR_MAX - size && start + size <= WINSHIPPING_EXPECTED_MODULE_RX_END && address >= start && address - start < size;
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    __atomic_store_n(&g_shellModuleQueryResult.status, 1, __ATOMIC_RELEASE);
    if (!shell_identity_matches()) {
        __atomic_store_n(&g_shellModuleQueryResult.status, -1, __ATOMIC_RELEASE);
        return NULL;
    }
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, sizeof(modules), (uintptr_t)&count) != 0 || !count || count >= ModuleCapacity) {
        __atomic_store_n(&g_shellModuleQueryResult.status, -2, __ATOMIC_RELEASE);
        return NULL;
    }
    g_shellModuleQueryResult.moduleCount = (uint32_t)count;
    for (size_t index = 0; index < count; ++index) {
        void *resolved = NULL;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"shell_probe_identity", (uintptr_t)&resolved) != 0 || !resolved) continue;
        const uintptr_t address = (uintptr_t)resolved;
        if (address < WINSHIPPING_EXPECTED_MODULE_RX_START || address >= WINSHIPPING_EXPECTED_MODULE_RX_END) continue;
        g_shellModuleQueryResult.identityAddress = address;
        if (!module_code_matches(modules[index], address)) {
            __atomic_store_n(&g_shellModuleQueryResult.status, -3, __ATOMIC_RELEASE);
            return NULL;
        }
        g_shellModuleQueryResult.moduleHandle = modules[index];
        ++g_shellModuleQueryResult.matches;
        if (g_shellModuleQueryResult.matches != 1) {
            __atomic_store_n(&g_shellModuleQueryResult.status, -4, __ATOMIC_RELEASE);
            return NULL;
        }
    }
    __atomic_store_n(&g_shellModuleQueryResult.status, g_shellModuleQueryResult.matches == 1 && g_shellModuleQueryResult.moduleHandle > 0 ? 2 : -5, __ATOMIC_RELEASE);
    return NULL;
}
