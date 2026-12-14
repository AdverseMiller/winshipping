#include <stddef.h>
#include <stdint.h>
#include "../../GoldhenCommand.h"

#define STAGE_MAGIC UINT64_C(0x57494E5354474531)

typedef struct ProcInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
    char version[6];
    uint64_t baseAddress;
} __attribute__((packed)) ProcInfo;

typedef struct StageResult {
    uint64_t magic;
    uint64_t stage;
    int64_t pid;
    int64_t directSdkVersion;
    uint64_t directSdkCarry;
    int64_t indirectSdkVersion;
    uint64_t indirectSdkCarry;
    int64_t processInfoStatus;
    uint64_t processInfoCarry;
    int32_t reportedPid;
    char reportedName[40];
    char reportedTitle[16];
    int64_t moduleListStatus;
    uint64_t moduleCarry;
    size_t moduleCount;
} StageResult;

_Static_assert(sizeof(ProcInfo) == 202, "GoldHEN process info ABI changed");

volatile StageResult stageResult = {.magic = STAGE_MAGIC};
static ProcInfo processInfo;
static int modules[512];
enum { ModuleCapacity = sizeof(modules) / sizeof(modules[0]) };

static long ps4_syscall0(long number) {
    long result;
    unsigned char failed;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
    return failed ? -1 : result;
}

static int equals_literal(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static long direct_goldhen_version(unsigned char *failed) {
    long result;
    unsigned char carry;
    uintptr_t returnedCommand = 0;
    uintptr_t returnedData = 0;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry), "+D"(returnedCommand), "+S"(returnedData) : "a"(500) : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory", "cc");
    *failed = carry;
    return result;
}

static long ps4_syscall3(long number, uintptr_t first, uintptr_t second, uintptr_t third, unsigned char *failed) {
    long result;
    unsigned char carry;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    uintptr_t returnedThird = third;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry), "+D"(returnedFirst), "+S"(returnedSecond), "+d"(returnedThird) : "a"(number) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    *failed = carry;
    return result;
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    stageResult.stage = 1;
    stageResult.pid = ps4_syscall0(20);
    stageResult.stage = 2;
    unsigned char failed = 0;
    stageResult.directSdkVersion = direct_goldhen_version(&failed);
    stageResult.directSdkCarry = failed;
    stageResult.stage = 3;
    stageResult.indirectSdkVersion = winshipping_goldhen_command_raw(0, 0, &failed);
    stageResult.indirectSdkCarry = failed;
    if (failed || stageResult.indirectSdkVersion != 0x00000100) return NULL;
    stageResult.stage = 4;
    stageResult.processInfoStatus = winshipping_goldhen_command_raw(4, (uintptr_t)&processInfo, &failed);
    stageResult.processInfoCarry = failed;
    stageResult.reportedPid = processInfo.pid;
    for (size_t index = 0; index < sizeof(stageResult.reportedName); ++index) stageResult.reportedName[index] = processInfo.name[index];
    for (size_t index = 0; index < sizeof(stageResult.reportedTitle); ++index) stageResult.reportedTitle[index] = processInfo.titleId[index];
    if (failed || stageResult.processInfoStatus != 0 || processInfo.pid != stageResult.pid || !equals_literal(processInfo.name, "SceShellUI", sizeof(processInfo.name)) || !equals_literal(processInfo.titleId, "NPXS20001", sizeof(processInfo.titleId))) return NULL;
    stageResult.stage = 5;
    size_t count = 0;
    stageResult.moduleListStatus = ps4_syscall3(592, (uintptr_t)modules, ModuleCapacity, (uintptr_t)&count, &failed);
    stageResult.moduleCarry = failed;
    stageResult.moduleCount = count;
    stageResult.stage = 6;
    return NULL;
}
