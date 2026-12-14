#include "ShellLoadPolicy.h"
#include "../../../GoldhenCommand.h"

#include <stddef.h>
#include <stdint.h>

#ifndef WINSHIPPING_SHELL_ACTION
#error Set WINSHIPPING_SHELL_ACTION to 6 (load) or 7 (unload)
#endif

#if WINSHIPPING_SHELL_ACTION == 6
#ifndef WINSHIPPING_SHELL_PRX_PATH
#error Set WINSHIPPING_SHELL_PRX_PATH to a staged target-relative /Temp path
#endif
#elif WINSHIPPING_SHELL_ACTION == 7
#ifndef WINSHIPPING_EXPECTED_MODULE_HANDLE
#error Set WINSHIPPING_EXPECTED_MODULE_HANDLE to the successful inert PRX load handle
#endif
#else
#error WINSHIPPING_SHELL_ACTION must be 6 or 7
#endif

#if WINSHIPPING_SHELL_ACTION == 7 && (WINSHIPPING_EXPECTED_MODULE_HANDLE <= 0 || WINSHIPPING_EXPECTED_MODULE_HANDLE > 2147483647)
#error Expected inert PRX module handle must be a positive 32-bit integer
#endif

enum { ModuleCapacity = 512, ProcessCapacity = 128, Ps4debugProcList = 257, Ps4debugProcCommand = 259, Ps4debugProcInfo = 8, GoldhenVersion = 0x100 };

typedef int (*DebugOutFn)(int, const char *);

typedef struct ShellLoadCommand {
    char processName[32];
    char prxPath[100];
    uint64_t result;
} __attribute__((packed)) ShellLoadCommand;

typedef struct ShellUnloadCommand {
    char processName[32];
    uint64_t module;
    uint64_t result;
} __attribute__((packed)) ShellUnloadCommand;

_Static_assert(sizeof(ShellLoadSourceInfo) == 202, "GoldHEN source info ABI changed");
_Static_assert(sizeof(ShellLoadProcessEntry) == 36, "ps4debug process entry ABI changed");
_Static_assert(sizeof(ShellLoadTargetInfo) == 188, "ps4debug target info ABI changed");
_Static_assert(sizeof(ShellLoadCommand) == 140, "GoldHEN command-6 ABI changed");
#if WINSHIPPING_SHELL_ACTION == 6
_Static_assert(sizeof(WINSHIPPING_SHELL_PRX_PATH) <= sizeof(((ShellLoadCommand *)0)->prxPath), "ShellUI PRX path exceeds GoldHEN ABI");
#endif
_Static_assert(sizeof(ShellUnloadCommand) == 48, "GoldHEN command-7 ABI changed");

static int modules[ModuleCapacity];
static ShellLoadProcessEntry processes[ProcessCapacity];

void *memset(void *destination, int value, size_t count) {
    volatile unsigned char *bytes = destination;
    for (size_t index = 0; index < count; ++index) bytes[index] = (unsigned char)value;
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

static void copy_literal(char *destination, size_t capacity, const char *source) {
    size_t index = 0;
    for (; index + 1u < capacity && source[index]; ++index) destination[index] = source[index];
    destination[index] = 0;
}

static char *append_text(char *cursor, char *end, const char *value) {
    while (*value && cursor + 1 < end) *cursor++ = *value++;
    return cursor;
}

static char *append_hex(char *cursor, char *end, uint64_t value) {
    static const char digits[] = "0123456789abcdef";
    cursor = append_text(cursor, end, "0x");
    for (unsigned index = 0; index < 16u && cursor + 1 < end; ++index) *cursor++ = digits[(value >> (60u - index * 4u)) & 15u];
    return cursor;
}

static void log_result(DebugOutFn debugOut, const char *stage, int32_t sourcePid, int32_t targetPid, long status, unsigned char carry, uint64_t result) {
    if (!debugOut) return;
    char line[192];
    char *cursor = line;
    char *end = line + sizeof(line);
    cursor = append_text(cursor, end, "winshipping ShellUI PRX: ");
    cursor = append_text(cursor, end, stage);
    cursor = append_text(cursor, end, " source=");
    cursor = append_hex(cursor, end, (uint32_t)sourcePid);
    cursor = append_text(cursor, end, " target=");
    cursor = append_hex(cursor, end, (uint32_t)targetPid);
    cursor = append_text(cursor, end, " status=");
    cursor = append_hex(cursor, end, (uint64_t)status);
    cursor = append_text(cursor, end, " carry=");
    cursor = append_hex(cursor, end, carry);
    cursor = append_text(cursor, end, " result=");
    cursor = append_hex(cursor, end, result);
    cursor = append_text(cursor, end, "\n");
    *cursor = 0;
    debugOut(0, line);
}

static DebugOutFn find_debug_out(void) {
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, sizeof(modules), (uintptr_t)&count) != 0 || !count || count > ModuleCapacity) return NULL;
    DebugOutFn result = NULL;
    for (size_t index = 0; index < count; ++index) {
        DebugOutFn candidate = NULL;
        if (ps4_syscall3(591, (uintptr_t)modules[index], (uintptr_t)"sceKernelDebugOutText", (uintptr_t)&candidate) != 0 || !candidate) continue;
        if (result && result != candidate) return NULL;
        result = candidate;
    }
    return result;
}

static int32_t current_target(void) {
    uint64_t count = 0;
    if (ps4_syscall2(Ps4debugProcList, 0, (uintptr_t)&count) != 0 || !count || count >= ProcessCapacity) return 0;
    const uint64_t expectedCount = count;
    if (ps4_syscall2(Ps4debugProcList, (uintptr_t)processes, (uintptr_t)&count) != 0 || count != expectedCount) return 0;
    const int32_t targetPid = shell_load_find_unique_target(processes, (size_t)count);
    if (!targetPid) return 0;
    ShellLoadTargetInfo target = {0};
    if (ps4_syscall3(Ps4debugProcCommand, (uintptr_t)targetPid, Ps4debugProcInfo, (uintptr_t)&target) != 0 || !shell_load_target_matches(&target, targetPid)) return 0;
    return targetPid;
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    const long sourcePid = ps4_syscall0(20);
    if (sourcePid <= 0 || sourcePid > INT32_MAX) return NULL;
    DebugOutFn debugOut = find_debug_out();
    if (!debugOut) return NULL;
    unsigned char versionCarry = 0;
    const long version = winshipping_goldhen_command_raw(0, 0, &versionCarry);
    if (version != GoldhenVersion) {
        log_result(debugOut, "version-rejected", (int32_t)sourcePid, 0, version, versionCarry, 0);
        return NULL;
    }
    ShellLoadSourceInfo source = {0};
    unsigned char infoCarry = 0;
    const long infoStatus = winshipping_goldhen_command_raw(4, (uintptr_t)&source, &infoCarry);
    if (infoCarry || infoStatus != 0 || !shell_load_source_matches(&source, (int32_t)sourcePid)) {
        log_result(debugOut, "source-rejected", (int32_t)sourcePid, 0, infoStatus, infoCarry, (uint32_t)source.pid);
        return NULL;
    }
    const int32_t targetPid = current_target();
    if (!targetPid || current_target() != targetPid) {
        log_result(debugOut, "target-rejected", (int32_t)sourcePid, targetPid, -1, 0, 0);
        return NULL;
    }
#if WINSHIPPING_SHELL_ACTION == 6
    ShellLoadCommand command = {0};
    copy_literal(command.processName, sizeof(command.processName), "SceShellUI");
    copy_literal(command.prxPath, sizeof(command.prxPath), WINSHIPPING_SHELL_PRX_PATH);
    unsigned char commandCarry = 0;
    const long commandStatus = winshipping_goldhen_command_raw(6, (uintptr_t)&command, &commandCarry);
    log_result(debugOut, shell_load_result_valid(commandStatus, commandCarry, command.result) ? "load-request-succeeded" : "load-failed", (int32_t)sourcePid, targetPid, commandStatus, commandCarry, command.result);
#else
    ShellUnloadCommand command = {0};
    copy_literal(command.processName, sizeof(command.processName), "SceShellUI");
    command.module = WINSHIPPING_EXPECTED_MODULE_HANDLE;
    unsigned char commandCarry = 0;
    const long commandStatus = winshipping_goldhen_command_raw(7, (uintptr_t)&command, &commandCarry);
    log_result(debugOut, shell_unload_result_valid(commandStatus, commandCarry, command.result) ? "unload-request-succeeded" : "unload-request-failed", (int32_t)sourcePid, targetPid, commandStatus, commandCarry, command.result);
#endif
    return NULL;
}
