#include "../GoldhenCommand.h"

#include <stddef.h>
#include <stdint.h>

#ifndef WINSHIPPING_EXPECTED_SOURCE_PID
#error Set WINSHIPPING_EXPECTED_SOURCE_PID to the inspected ScePartyDaemon PID
#endif
#ifndef WINSHIPPING_GAME_CONTROL_ACTION
#error Set WINSHIPPING_GAME_CONTROL_ACTION to 0 (probe), 1 (start), or 2 (stop)
#endif

#if WINSHIPPING_EXPECTED_SOURCE_PID <= 0 || WINSHIPPING_EXPECTED_SOURCE_PID > 2147483647
#error Invalid pinned ScePartyDaemon PID
#endif
#if WINSHIPPING_GAME_CONTROL_ACTION < 0 || WINSHIPPING_GAME_CONTROL_ACTION > 2
#error Invalid game-control action
#endif

enum { ModuleCapacity = 512, ActionProbe = 0, ActionStart = 1, ActionStop = 2 };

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
    char name[256];
    void *codeBase;
    uint32_t codeSize;
    uint8_t trailing[0x160 - 0x114];
} ModuleInfo;

typedef struct LncAppParam {
    uint32_t size;
    uint32_t userId;
    uint32_t appOptions;
    uint32_t padding;
    uint64_t crashReport;
    uint32_t flags;
    uint32_t reserved;
} LncAppParam;

typedef struct GameControlResult {
    uint64_t magic;
    uint64_t launchAddress;
    uint64_t foregroundUserAddress;
    uint64_t getAppIdAddress;
    uint64_t killAddress;
    int32_t status;
    int32_t action;
    int32_t expectedSourcePid;
    int32_t moduleCount;
    int32_t userId;
    int32_t apiResult;
    int32_t appId;
    int32_t reserved;
    int32_t moduleMatches[4];
    int32_t symbolMatches[4];
} GameControlResult;

typedef int32_t (*ForegroundUserFn)(int32_t *);
typedef int32_t (*LaunchAppFn)(const char *, const char *const *, LncAppParam *);
typedef int32_t (*GetAppIdFn)(void);
typedef int32_t (*KillAppFn)(uint32_t, int32_t, int32_t, int32_t);

_Static_assert(sizeof(ProcInfo) == 202, "GoldHEN process info ABI changed");
_Static_assert(sizeof(ModuleInfo) == 0x160, "PS4 module info ABI changed");
_Static_assert(offsetof(ModuleInfo, codeBase) == 0x108, "PS4 module info code-base offset changed");
_Static_assert(sizeof(LncAppParam) == 32, "PS4 LNC parameter ABI changed");
_Static_assert(sizeof(GameControlResult) == 104, "Game-control result ABI changed");

__attribute__((visibility("default"))) GameControlResult g_gameControlResult = {.magic = UINT64_C(0x5753474354524c31), .action = WINSHIPPING_GAME_CONTROL_ACTION, .expectedSourcePid = WINSHIPPING_EXPECTED_SOURCE_PID, .userId = -1};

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

static int module_name_matches(const char *actual, const char *expected, size_t capacity) {
    const char *basename = actual;
    for (size_t index = 0; index < capacity && actual[index]; ++index) {
        if (actual[index] == '/') basename = actual + index + 1;
    }
    return literal_matches(basename, expected, capacity - (size_t)(basename - actual));
}

static int source_identity_matches(void) {
    if (ps4_syscall0(20) != WINSHIPPING_EXPECTED_SOURCE_PID) return 0;
    ProcInfo info = {0};
    unsigned char carry = 0;
    const long status = winshipping_goldhen_command_raw(4, (uintptr_t)&info, &carry);
    return !carry && status == 0 && info.pid == WINSHIPPING_EXPECTED_SOURCE_PID && literal_matches(info.name, "ScePartyDaemon", sizeof(info.name)) && literal_matches(info.titleId, "NPXS21002", sizeof(info.titleId));
}

static int resolve_export(const char *moduleName, const char *symbolName, uint64_t *address, int resultIndex) {
    int matches = 0;
    for (int index = 0; index < g_gameControlResult.moduleCount; ++index) {
        ModuleInfo info = {.size = sizeof(info)};
        if (ps4_syscall2(593, (uintptr_t)modules[index], (uintptr_t)&info) != 0 || !module_name_matches(info.name, moduleName, sizeof(info.name))) continue;
        ++g_gameControlResult.moduleMatches[resultIndex];
        void *resolved = NULL;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)symbolName, (uintptr_t)&resolved) != 0 || !resolved) continue;
        ++g_gameControlResult.symbolMatches[resultIndex];
        const uintptr_t codeBase = (uintptr_t)info.codeBase;
        if (codeBase < 0x10000 || !info.codeSize || codeBase > UINTPTR_MAX - info.codeSize || (uintptr_t)resolved < codeBase || (uintptr_t)resolved - codeBase >= info.codeSize) return -1;
        *address = (uintptr_t)resolved;
        ++matches;
    }
    return matches == 1 ? 0 : -1;
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    __atomic_store_n(&g_gameControlResult.status, 1, __ATOMIC_RELEASE);
    if (!source_identity_matches()) {
        __atomic_store_n(&g_gameControlResult.status, -1, __ATOMIC_RELEASE);
        return NULL;
    }
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, sizeof(modules), (uintptr_t)&count) != 0 || !count || count >= ModuleCapacity) {
        __atomic_store_n(&g_gameControlResult.status, -2, __ATOMIC_RELEASE);
        return NULL;
    }
    g_gameControlResult.moduleCount = (int32_t)count;
    const int launchStatus = resolve_export("libSceSystemService.sprx", "sceSystemServiceLaunchApp", &g_gameControlResult.launchAddress, 0);
    const int foregroundStatus = resolve_export("libSceUserService.sprx", "sceUserServiceGetForegroundUser", &g_gameControlResult.foregroundUserAddress, 1);
    if (launchStatus != 0 || foregroundStatus != 0) {
        __atomic_store_n(&g_gameControlResult.status, -3, __ATOMIC_RELEASE);
        return NULL;
    }
    const int appStatus = resolve_export("libSceSystemService.sprx", "sceSystemServiceGetAppIdOfBigApp", &g_gameControlResult.getAppIdAddress, 2);
    const int killStatus = resolve_export("libSceSystemService.sprx", "sceSystemServiceKillApp", &g_gameControlResult.killAddress, 3);
    if (appStatus != 0 || killStatus != 0) {
        __atomic_store_n(&g_gameControlResult.status, -4, __ATOMIC_RELEASE);
        return NULL;
    }
    if (WINSHIPPING_GAME_CONTROL_ACTION == ActionProbe) {
        g_gameControlResult.appId = ((GetAppIdFn)(uintptr_t)g_gameControlResult.getAppIdAddress)();
        __atomic_store_n(&g_gameControlResult.status, 2, __ATOMIC_RELEASE);
        return NULL;
    }
    if (WINSHIPPING_GAME_CONTROL_ACTION == ActionStart) {
        int32_t userId = -1;
        const int32_t userStatus = ((ForegroundUserFn)(uintptr_t)g_gameControlResult.foregroundUserAddress)(&userId);
        g_gameControlResult.userId = userId;
        if (userStatus != 0 || userId < 0) {
            g_gameControlResult.apiResult = userStatus;
            __atomic_store_n(&g_gameControlResult.status, -5, __ATOMIC_RELEASE);
            return NULL;
        }
        LncAppParam parameter = {.size = sizeof(parameter), .userId = (uint32_t)userId};
        const int32_t result = ((LaunchAppFn)(uintptr_t)g_gameControlResult.launchAddress)("CUSA07022", NULL, &parameter);
        g_gameControlResult.apiResult = result;
        __atomic_store_n(&g_gameControlResult.status, result >= 0 ? 3 : -6, __ATOMIC_RELEASE);
        return NULL;
    }
    const int32_t appId = ((GetAppIdFn)(uintptr_t)g_gameControlResult.getAppIdAddress)();
    g_gameControlResult.appId = appId;
    if ((uint32_t)appId < UINT32_C(0x60000000) || (uint32_t)appId >= UINT32_C(0x61000000)) {
        __atomic_store_n(&g_gameControlResult.status, -7, __ATOMIC_RELEASE);
        return NULL;
    }
    const int32_t result = ((KillAppFn)(uintptr_t)g_gameControlResult.killAddress)((uint32_t)appId, -1, 0, 0);
    g_gameControlResult.apiResult = result;
    __atomic_store_n(&g_gameControlResult.status, result == 0 ? 4 : -8, __ATOMIC_RELEASE);
    return NULL;
}
