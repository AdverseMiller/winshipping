#include <stddef.h>
#include <stdint.h>
#include "../../GoldhenCommand.h"

#error Retired GamePrecheck payload after a kernel fault; preserve this source for offline forensics only

#ifndef WINSHIPPING_EXPECTED_SOURCE_PID
#error Set WINSHIPPING_EXPECTED_SOURCE_PID to the freshly inspected PayLoader source PID
#endif

#ifndef WINSHIPPING_EXPECTED_GAME_PID
#error Set WINSHIPPING_EXPECTED_GAME_PID to the freshly inspected target PID
#endif

#if WINSHIPPING_EXPECTED_SOURCE_PID <= 0 || WINSHIPPING_EXPECTED_GAME_PID <= 0
#error Both expected PIDs must be positive
#endif

#define GAME_PRECHECK_MAGIC UINT64_C(0x575350415947414D)
#define GOLDHEN_SDK_VERSION 0x00000100u
#define BUILD_STRING_RVA UINT64_C(0x0D4C119C)

enum { ModuleCapacity = 512, ProcessCapacity = 512, MapCapacity = 8192, Ps4debugProcList = 257, Ps4debugProcRead = 258, Ps4debugProcCommand = 259, Ps4debugVmMap = 4, Ps4debugProcInfo = 8 };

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

typedef struct TargetInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
} __attribute__((packed)) TargetInfo;

typedef struct ProcessEntry {
    char name[32];
    int32_t pid;
} __attribute__((packed)) ProcessEntry;

typedef struct VmMapEntry {
    uint64_t start;
    uint64_t end;
    uint64_t offset;
    uint64_t protection;
    char name[32];
} __attribute__((packed)) VmMapEntry;

typedef struct VmMapRequest {
    VmMapEntry *entries;
    uint64_t count;
} __attribute__((packed)) VmMapRequest;

typedef struct GamePrecheckResult {
    uint64_t magic;
    uint32_t stage;
    uint32_t verdict;
    int32_t sourcePid;
    int32_t gamePid;
    uint64_t sdkVersion;
    uint32_t sdkVersionCarry;
    uint32_t processCount;
    uint32_t targetCount;
    uint32_t mapCount;
    uint32_t executableCount;
    uint32_t duplicateCandidates;
    uint64_t executableBase;
    uint64_t buildAddress;
} GamePrecheckResult;

_Static_assert(sizeof(ProcInfo) == 202, "GoldHEN proc_info ABI changed");
_Static_assert(sizeof(TargetInfo) == 188, "ps4debug process info ABI changed");
_Static_assert(sizeof(ProcessEntry) == 36, "ps4debug process entry ABI changed");
_Static_assert(sizeof(VmMapEntry) == 64, "ps4debug VM map entry ABI changed");
_Static_assert(sizeof(VmMapRequest) == 16, "ps4debug VM map request ABI changed");

volatile GamePrecheckResult winshippingGamePrecheck = {.magic = GAME_PRECHECK_MAGIC};
static int modules[ModuleCapacity];
static ProcessEntry processes[ProcessCapacity];
static VmMapEntry maps[MapCapacity];
static uint8_t buildBytes[96];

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

static long ps4_proc_read(uintptr_t pid, uint64_t address, void *destination, uint64_t length) {
    long result;
    unsigned char failed;
    uintptr_t returnedPid = pid;
    uintptr_t returnedAddress = (uintptr_t)address;
    uintptr_t returnedDestination = (uintptr_t)destination;
    register uintptr_t returnedLength __asm__("r10") = (uintptr_t)length;
    register uintptr_t returnedWrite __asm__("r8") = 0;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(returnedPid), "+S"(returnedAddress), "+d"(returnedDestination), "+r"(returnedLength), "+r"(returnedWrite) : "a"(Ps4debugProcRead) : "rcx", "r9", "r11", "memory", "cc");
    return failed ? -1 : result;
}

static int equals_literal(const char *actual, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static int contains_literal(const char *actual, size_t capacity, const char *needle) {
    for (size_t start = 0; start < capacity && actual[start]; ++start) {
        size_t index = 0;
        while (start + index < capacity && needle[index] && actual[start + index] == needle[index]) ++index;
        if (!needle[index]) return 1;
    }
    return 0;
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

static void log_numbers(DebugOutFn debugOut, const char *label) {
    char line[224];
    char *cursor = line;
    char *end = line + sizeof(line);
    cursor = append_text(cursor, end, "winshipping game precheck: ");
    cursor = append_text(cursor, end, label);
    cursor = append_text(cursor, end, " source=");
    cursor = append_hex(cursor, end, (uint32_t)winshippingGamePrecheck.sourcePid);
    cursor = append_text(cursor, end, " target=");
    cursor = append_hex(cursor, end, (uint32_t)winshippingGamePrecheck.gamePid);
    cursor = append_text(cursor, end, " processes=");
    cursor = append_hex(cursor, end, winshippingGamePrecheck.processCount);
    cursor = append_text(cursor, end, " maps=");
    cursor = append_hex(cursor, end, winshippingGamePrecheck.mapCount);
    cursor = append_text(cursor, end, " base=");
    cursor = append_hex(cursor, end, winshippingGamePrecheck.executableBase);
    cursor = append_text(cursor, end, "\n");
    *cursor = 0;
    debugOut(0, line);
}

static DebugOutFn find_debug_out(void) {
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, ModuleCapacity, (uintptr_t)&count) != 0 || count == 0 || count >= ModuleCapacity) return NULL;
    DebugOutFn result = NULL;
    for (size_t index = 0; index < count; ++index) {
        DebugOutFn candidate = NULL;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&candidate) != 0 || !candidate) continue;
        if (result && result != candidate) return NULL;
        result = candidate;
    }
    return result;
}

static int unique_game(DebugOutFn debugOut) {
    uint64_t count = 0;
    if (ps4_syscall2(Ps4debugProcList, 0, (uintptr_t)&count) != 0 || count == 0 || count >= ProcessCapacity) {
        debugOut(0, "winshipping game precheck: FAIL process count unavailable or beyond bound; no PRX load\n");
        return 0;
    }
    winshippingGamePrecheck.processCount = (uint32_t)count;
    if (ps4_syscall2(Ps4debugProcList, (uintptr_t)processes, (uintptr_t)&count) != 0) {
        debugOut(0, "winshipping game precheck: FAIL process list unavailable; no PRX load\n");
        return 0;
    }
    unsigned targets = 0;
    for (size_t index = 0; index < count; ++index) {
        if (!equals_literal(processes[index].name, "eboot.bin", sizeof(processes[index].name))) continue;
        ++targets;
        if (processes[index].pid != WINSHIPPING_EXPECTED_GAME_PID) {
            debugOut(0, "winshipping game precheck: FAIL eboot PID differs from build; no PRX load\n");
            return 0;
        }
    }
    winshippingGamePrecheck.targetCount = targets;
    uint64_t afterCount = 0;
    if (ps4_syscall2(Ps4debugProcList, 0, (uintptr_t)&afterCount) != 0 || afterCount != count || targets != 1) {
        debugOut(0, "winshipping game precheck: FAIL eboot process list changed or ambiguous; no PRX load\n");
        return 0;
    }
    TargetInfo info = {0};
    if (ps4_syscall3(Ps4debugProcCommand, WINSHIPPING_EXPECTED_GAME_PID, Ps4debugProcInfo, (uintptr_t)&info) != 0 || info.pid != WINSHIPPING_EXPECTED_GAME_PID || !equals_literal(info.name, "eboot.bin", sizeof(info.name)) || !equals_literal(info.titleId, "CUSA07022", sizeof(info.titleId)) || !equals_literal(info.contentId, "UP1477-CUSA07022_00-FORTNITETESTING1", sizeof(info.contentId))) {
        debugOut(0, "winshipping game precheck: FAIL target PID/name/title/content identity; no PRX load\n");
        return 0;
    }
    return 1;
}

static int checked_maps(DebugOutFn debugOut) {
    VmMapRequest request = {0};
    if (ps4_syscall3(Ps4debugProcCommand, WINSHIPPING_EXPECTED_GAME_PID, Ps4debugVmMap, (uintptr_t)&request) != 0 || request.count <= 1 || request.count >= MapCapacity) {
        debugOut(0, "winshipping game precheck: FAIL VM-map count unavailable or beyond bound; no PRX load\n");
        return 0;
    }
    const uint64_t expectedCount = request.count;
    request.entries = maps;
    if (ps4_syscall3(Ps4debugProcCommand, WINSHIPPING_EXPECTED_GAME_PID, Ps4debugVmMap, (uintptr_t)&request) != 0 || request.count != expectedCount) {
        debugOut(0, "winshipping game precheck: FAIL VM-map read unavailable; no PRX load\n");
        return 0;
    }
    VmMapRequest after = {0};
    if (ps4_syscall3(Ps4debugProcCommand, WINSHIPPING_EXPECTED_GAME_PID, Ps4debugVmMap, (uintptr_t)&after) != 0 || after.count != expectedCount) {
        debugOut(0, "winshipping game precheck: FAIL VM-map changed during read; no PRX load\n");
        return 0;
    }
    winshippingGamePrecheck.mapCount = (uint32_t)(expectedCount - 1);
    static const char expectedBuild[] = "++Fortnite+Release-43.11-CL-60687381";
    unsigned executableCount = 0;
    unsigned matches = 0;
    unsigned duplicates = 0;
    for (size_t index = 1; index < expectedCount; ++index) {
        const VmMapEntry *map = &maps[index];
        if (contains_literal(map->name, sizeof(map->name), "NativeSnapshotProbe") || contains_literal(map->name, sizeof(map->name), "winshipping_game_probe")) ++duplicates;
        if (!equals_literal(map->name, "executable", sizeof(map->name)) || (map->protection & 5) != 5 || map->start < 0x10000 || map->end <= map->start || map->start > UINT64_MAX - BUILD_STRING_RVA) continue;
        ++executableCount;
        const uint64_t address = map->start + BUILD_STRING_RVA;
        if (address > map->end || sizeof(buildBytes) > map->end - address || sizeof(expectedBuild) * 2 > sizeof(buildBytes)) continue;
        if (ps4_proc_read(WINSHIPPING_EXPECTED_GAME_PID, address, buildBytes, sizeof(buildBytes)) != 0) continue;
        int exact = 1;
        for (size_t character = 0; character < sizeof(expectedBuild); ++character) {
            if (buildBytes[character * 2] != (uint8_t)expectedBuild[character] || buildBytes[character * 2 + 1] != 0) { exact = 0; break; }
        }
        if (!exact) continue;
        ++matches;
        winshippingGamePrecheck.executableBase = map->start;
        winshippingGamePrecheck.buildAddress = address;
    }
    winshippingGamePrecheck.executableCount = executableCount;
    winshippingGamePrecheck.duplicateCandidates = duplicates;
    if (duplicates || executableCount != 1 || matches != 1) {
        debugOut(0, "winshipping game precheck: FAIL executable/build/duplicate-map check; no PRX load\n");
        return 0;
    }
    return 1;
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    winshippingGamePrecheck.stage = 1;
    const long pid = ps4_syscall0(20);
    winshippingGamePrecheck.sourcePid = (int32_t)pid;
    winshippingGamePrecheck.gamePid = WINSHIPPING_EXPECTED_GAME_PID;
    if (pid <= 0) return NULL;
    DebugOutFn debugOut = find_debug_out();
    if (!debugOut) return NULL;
    if (pid != WINSHIPPING_EXPECTED_SOURCE_PID) {
        debugOut(0, "winshipping game precheck: FAIL PayLoader source PID differs from build; no PRX load\n");
        return NULL;
    }

    winshippingGamePrecheck.stage = 2;
    unsigned char versionCarry = 0;
    const long version = winshipping_goldhen_command_raw(0, 0, &versionCarry);
    winshippingGamePrecheck.sdkVersion = (uint64_t)version;
    winshippingGamePrecheck.sdkVersionCarry = versionCarry;
    if (version != GOLDHEN_SDK_VERSION) {
        debugOut(0, "winshipping game precheck: FAIL GoldHEN SDK raw version; no PRX load\n");
        return NULL;
    }
    ProcInfo source = {0};
    unsigned char infoCarry = 0;
    const long infoStatus = winshipping_goldhen_command_raw(4, (uintptr_t)&source, &infoCarry);
    if (infoCarry || infoStatus != 0 || source.pid != pid || !equals_literal(source.name, "ScePartyDaemon", sizeof(source.name)) || !equals_literal(source.titleId, "NPXS21002", sizeof(source.titleId))) {
        debugOut(0, "winshipping game precheck: FAIL PayLoader source name/title; no PRX load\n");
        return NULL;
    }

    winshippingGamePrecheck.stage = 3;
    if (!unique_game(debugOut)) return NULL;
    winshippingGamePrecheck.stage = 4;
    if (!checked_maps(debugOut)) return NULL;
    winshippingGamePrecheck.stage = 5;
    if (!unique_game(debugOut)) return NULL;
    winshippingGamePrecheck.stage = 6;
    winshippingGamePrecheck.verdict = 1;
    log_numbers(debugOut, "PRECHECK_OK exact 43.11-CL-60687381; no PRX load");
    return NULL;
}
