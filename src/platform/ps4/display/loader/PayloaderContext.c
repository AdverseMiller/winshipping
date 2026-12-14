#include <stddef.h>
#include <stdint.h>
#include "../../GoldhenCommand.h"

#ifndef WINSHIPPING_EXPECTED_SOURCE_PID
#error Set WINSHIPPING_EXPECTED_SOURCE_PID to the freshly inspected PayLoader source PID
#endif

#if WINSHIPPING_EXPECTED_SOURCE_PID <= 0
#error WINSHIPPING_EXPECTED_SOURCE_PID must be positive
#endif

#define PAYLOADER_CONTEXT_MAGIC UINT64_C(0x5753504159435458)
#define GOLDHEN_SDK_VERSION 0x00000100u

typedef int (*DebugOutFn)(int, const char *);

typedef struct ProcInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
    char version[6];
    uint64_t baseAddress;
} __attribute__((packed)) ProcInfo;

typedef struct PayloaderContextResult {
    uint64_t magic;
    uint32_t stage;
    uint32_t verdict;
    int64_t pid;
    int64_t directSdkVersion;
    int64_t indirectSdkVersion;
    int64_t processInfoStatus;
    int64_t processListStatus;
    uint64_t processCount;
    uint32_t directSdkCarry;
    uint32_t indirectSdkCarry;
    uint32_t processInfoCarry;
    uint32_t processListCarry;
    int32_t reportedPid;
    uint32_t moduleCount;
    char reportedName[40];
    char reportedTitle[16];
} PayloaderContextResult;

_Static_assert(sizeof(ProcInfo) == 202, "GoldHEN proc_info ABI changed");

volatile PayloaderContextResult winshippingPayloaderContext = {.magic = PAYLOADER_CONTEXT_MAGIC};
static int modules[512];

static long ps4_syscall0(long number) {
    long result;
    unsigned char failed;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
    return failed ? -1 : result;
}

static long ps4_syscall2_raw(long number, uintptr_t first, uintptr_t second, unsigned char *carry) {
    long result;
    unsigned char failed;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(returnedFirst), "+S"(returnedSecond) : "a"(number) : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory", "cc");
    *carry = failed;
    return result;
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

static long direct_goldhen_version(unsigned char *carry) {
    long result;
    unsigned char failed;
    uintptr_t returnedCommand = 0;
    uintptr_t returnedData = 0;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(returnedCommand), "+S"(returnedData) : "a"(500) : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory", "cc");
    *carry = failed;
    return result;
}

static int equals_literal(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static void copy_field(volatile char *destination, const char *source, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) destination[index] = source[index];
}

static char *append_text(char *cursor, char *end, const char *value) {
    while (*value && cursor + 1 < end) *cursor++ = *value++;
    return cursor;
}

static char *append_hex(char *cursor, char *end, uint64_t value) {
    static const char digits[] = "0123456789abcdef";
    cursor = append_text(cursor, end, "0x");
    for (unsigned index = 0; index < 16 && cursor + 1 < end; ++index) *cursor++ = digits[(value >> (60 - index * 4)) & 0xf];
    return cursor;
}

static char *append_field(char *cursor, char *end, const char *value, size_t capacity) {
    for (size_t index = 0; index < capacity && value[index] && cursor + 1 < end; ++index) {
        const unsigned char character = (unsigned char)value[index];
        *cursor++ = character >= 0x20 && character <= 0x7e ? (char)character : '?';
    }
    return cursor;
}

static void log_versions(DebugOutFn debugOut, long pid, long directVersion, unsigned char directCarry, long indirectVersion, unsigned char indirectCarry) {
    char line[192];
    char *cursor = line;
    char *end = line + sizeof(line);
    cursor = append_text(cursor, end, "winshipping PayLoader context: pid=");
    cursor = append_hex(cursor, end, (uint64_t)pid);
    cursor = append_text(cursor, end, " direct500=");
    cursor = append_hex(cursor, end, (uint64_t)directVersion);
    cursor = append_text(cursor, end, " carry=");
    cursor = append_hex(cursor, end, directCarry);
    cursor = append_text(cursor, end, " indirect0/500=");
    cursor = append_hex(cursor, end, (uint64_t)indirectVersion);
    cursor = append_text(cursor, end, " carry=");
    cursor = append_hex(cursor, end, indirectCarry);
    cursor = append_text(cursor, end, "\n");
    *cursor = 0;
    debugOut(0, line);
}

static void log_process_info(DebugOutFn debugOut, long status, unsigned char carry, const ProcInfo *info) {
    char line[192];
    char *cursor = line;
    char *end = line + sizeof(line);
    cursor = append_text(cursor, end, "winshipping PayLoader context: cmd4=");
    cursor = append_hex(cursor, end, (uint64_t)status);
    cursor = append_text(cursor, end, " carry=");
    cursor = append_hex(cursor, end, carry);
    cursor = append_text(cursor, end, " reported_pid=");
    cursor = append_hex(cursor, end, (uint32_t)info->pid);
    cursor = append_text(cursor, end, " name=");
    cursor = append_field(cursor, end, info->name, sizeof(info->name));
    cursor = append_text(cursor, end, " title=");
    cursor = append_field(cursor, end, info->titleId, sizeof(info->titleId));
    cursor = append_text(cursor, end, "\n");
    *cursor = 0;
    debugOut(0, line);
}

static void log_process_list(DebugOutFn debugOut, long status, unsigned char carry, uint64_t count) {
    char line[160];
    char *cursor = line;
    char *end = line + sizeof(line);
    cursor = append_text(cursor, end, "winshipping PayLoader context: ps4debug257=");
    cursor = append_hex(cursor, end, (uint64_t)status);
    cursor = append_text(cursor, end, " carry=");
    cursor = append_hex(cursor, end, carry);
    cursor = append_text(cursor, end, " count=");
    cursor = append_hex(cursor, end, count);
    cursor = append_text(cursor, end, "\n");
    *cursor = 0;
    debugOut(0, line);
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    winshippingPayloaderContext.stage = 1;
    const long pid = ps4_syscall0(20);
    winshippingPayloaderContext.pid = pid;
    if (pid <= 0) return NULL;

    winshippingPayloaderContext.stage = 2;
    const size_t capacity = sizeof(modules) / sizeof(modules[0]);
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, capacity, (uintptr_t)&count) != 0 || count == 0 || count >= capacity) return NULL;
    winshippingPayloaderContext.moduleCount = (uint32_t)count;

    winshippingPayloaderContext.stage = 3;
    DebugOutFn debugOut = NULL;
    for (size_t index = 0; index < count; ++index) {
        DebugOutFn candidate = NULL;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&candidate) != 0 || !candidate) continue;
        if (debugOut && debugOut != candidate) return NULL;
        debugOut = candidate;
    }
    if (!debugOut) return NULL;
    if (pid != WINSHIPPING_EXPECTED_SOURCE_PID) {
        debugOut(0, "winshipping PayLoader context: FAIL source PID differs from build; no PRX load\n");
        return NULL;
    }

    winshippingPayloaderContext.stage = 4;
    unsigned char directCarry = 0;
    const long directVersion = direct_goldhen_version(&directCarry);
    winshippingPayloaderContext.directSdkVersion = directVersion;
    winshippingPayloaderContext.directSdkCarry = directCarry;
    unsigned char indirectCarry = 0;
    const long indirectVersion = winshipping_goldhen_command_raw(0, 0, &indirectCarry);
    winshippingPayloaderContext.indirectSdkVersion = indirectVersion;
    winshippingPayloaderContext.indirectSdkCarry = indirectCarry;
    log_versions(debugOut, pid, directVersion, directCarry, indirectVersion, indirectCarry);

    winshippingPayloaderContext.stage = 5;
    ProcInfo info = {0};
    unsigned char infoCarry = 0;
    const long infoStatus = winshipping_goldhen_command_raw(4, (uintptr_t)&info, &infoCarry);
    winshippingPayloaderContext.processInfoStatus = infoStatus;
    winshippingPayloaderContext.processInfoCarry = infoCarry;
    winshippingPayloaderContext.reportedPid = info.pid;
    copy_field(winshippingPayloaderContext.reportedName, info.name, sizeof(info.name));
    copy_field(winshippingPayloaderContext.reportedTitle, info.titleId, sizeof(info.titleId));
    log_process_info(debugOut, infoStatus, infoCarry, &info);

    winshippingPayloaderContext.stage = 6;
    uint64_t processCount = 0;
    unsigned char listCarry = 0;
    const long listStatus = ps4_syscall2_raw(257, 0, (uintptr_t)&processCount, &listCarry);
    winshippingPayloaderContext.processListStatus = listStatus;
    winshippingPayloaderContext.processListCarry = listCarry;
    winshippingPayloaderContext.processCount = processCount;
    log_process_list(debugOut, listStatus, listCarry, processCount);

    winshippingPayloaderContext.stage = 7;
    if (directVersion == GOLDHEN_SDK_VERSION && indirectVersion == GOLDHEN_SDK_VERSION && !infoCarry && infoStatus == 0 && info.pid == pid && equals_literal(info.name, "ScePartyDaemon", sizeof(info.name)) && equals_literal(info.titleId, "NPXS21002", sizeof(info.titleId)) && !listCarry && listStatus == 0 && processCount > 0 && processCount < 512) {
        winshippingPayloaderContext.verdict = 1;
        debugOut(0, "winshipping PayLoader context: ABI_READY source=ScePartyDaemon/NPXS21002; no PRX load\n");
    } else {
        debugOut(0, "winshipping PayLoader context: ABI_FAIL; no PRX load\n");
    }
    return NULL;
}
