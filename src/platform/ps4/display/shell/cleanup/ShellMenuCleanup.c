#include "../../../GoldhenCommand.h"
#include "../ShellUpdateHook.h"
#include "../ShellMenuBridge.h"

#include <stddef.h>
#include <stdint.h>

enum { ModuleCapacity = 512, ShellStateInstalled = 2, ShellStateRestored = 3, QueryRead = 1, QueryExec = 4, HidePollCount = 300, HidePollMicroseconds = 10000 };

typedef int (*DebugOutFn)(int, const char *);
typedef int (*QueryProtectionFn)(const void *, void **, void **, int *);
typedef int (*SleepFn)(unsigned int);
typedef int (*HideFn)(void);
typedef int (*RemoveFn)(void);
typedef struct SourceInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
    char version[6];
    uint64_t baseAddress;
} __attribute__((packed)) SourceInfo;

_Static_assert(sizeof(SourceInfo) == 202, "GoldHEN process info ABI changed");
_Static_assert(offsetof(ShellUpdateHookStats, state) == 72, "ShellUI hook state offset changed");

static int modules[ModuleCapacity];

void *memset(void *destination, int value, size_t count) {
    volatile uint8_t *bytes = destination;
    for (size_t index = 0; index < count; ++index) bytes[index] = (uint8_t)value;
    return destination;
}

static long syscall0(long number) {
    long result;
    unsigned char carry;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
    return carry ? -1 : result;
}

static long syscall3(long number, uintptr_t first, uintptr_t second, uintptr_t third) {
    long result;
    unsigned char carry;
    uintptr_t returnedFirst = first;
    uintptr_t returnedSecond = second;
    uintptr_t returnedThird = third;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry), "+D"(returnedFirst), "+S"(returnedSecond), "+d"(returnedThird) : "a"(number) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    return carry ? -1 : result;
}

static int same_field(const char *value, size_t capacity, const char *expected) {
    for (size_t index = 0; index < capacity; ++index) {
        if (value[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static void *resolve_symbol(const char *name) {
    size_t count = 0;
    if (syscall3(592, (uintptr_t)modules, sizeof(modules), (uintptr_t)&count) != 0 || !count || count > ModuleCapacity) return NULL;
    void *result = NULL;
    for (size_t index = 0; index < count; ++index) {
        void *candidate = NULL;
        if (syscall3(591, (uintptr_t)modules[index], (uintptr_t)name, (uintptr_t)&candidate) != 0 || !candidate) continue;
        if (result && result != candidate) return NULL;
        result = candidate;
    }
    return result;
}

static int menu_module(void) {
    size_t count = 0;
    if (syscall3(592, (uintptr_t)modules, sizeof(modules), (uintptr_t)&count) != 0 || !count || count > ModuleCapacity) return -1;
    int selected = -1;
    for (size_t index = 0; index < count; ++index) {
        void *identity = NULL;
        if (syscall3(591, (uintptr_t)modules[index], (uintptr_t)"shell_menu_identity", (uintptr_t)&identity) != 0 || !identity) continue;
        if (selected >= 0) return -1;
        selected = modules[index];
    }
    return selected;
}

static void *module_symbol(int module, const char *name) {
    void *resolved = NULL;
    return module >= 0 && syscall3(591, (uintptr_t)module, (uintptr_t)name, (uintptr_t)&resolved) == 0 ? resolved : NULL;
}

static int mapped_span(QueryProtectionFn query, uintptr_t address, size_t size, int required) {
    void *begin = NULL;
    void *end = NULL;
    int protection = 0;
    if (!query || address < 0x10000u || address > UINTPTR_MAX - size || query((const void *)address, &begin, &end, &protection) != 0) return 0;
    return (uintptr_t)begin <= address && (uintptr_t)end >= address + size && (protection & required) == required;
}

static uint64_t target_literal(uintptr_t entry) {
    uint64_t result = 0;
    volatile const uint8_t *bytes = (volatile const uint8_t *)(entry + 6u);
    for (size_t index = 0; index < 8u; ++index) result |= (uint64_t)bytes[index] << (index * 8u);
    return result;
}

static int entry_matches(uintptr_t entry, uintptr_t target) {
    volatile const uint8_t *bytes = (volatile const uint8_t *)entry;
    return bytes[0] == 0xff && bytes[1] == 0x25 && bytes[2] == 0 && bytes[3] == 0 && bytes[4] == 0 && bytes[5] == 0 && bytes[14] == 0x90 && bytes[15] == 0x90 && target_literal(entry) == target;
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

static void log_result(DebugOutFn debugOut, const char *stage, int result) {
    if (!debugOut) return;
    char line[160];
    char *cursor = line;
    char *end = line + sizeof(line);
    cursor = append_text(cursor, end, "winshipping ShellUI menu cleanup: ");
    cursor = append_text(cursor, end, stage);
    cursor = append_text(cursor, end, " result=");
    cursor = append_hex(cursor, end, (uint64_t)(int64_t)result);
    cursor = append_text(cursor, end, "\n");
    *cursor = 0;
    debugOut(0, line);
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    const long shellPid = syscall0(20);
    if (shellPid <= 0 || shellPid > INT32_MAX) return NULL;
    DebugOutFn debugOut = (DebugOutFn)resolve_symbol("sceKernelDebugOutText");
    QueryProtectionFn query = (QueryProtectionFn)resolve_symbol("sceKernelQueryMemoryProtection");
    SleepFn sleepMicroseconds = (SleepFn)resolve_symbol("sceKernelUsleep");
    if (!debugOut || !query || !sleepMicroseconds) return NULL;
    unsigned char carry = 0;
    SourceInfo source = {0};
    const long sourceStatus = winshipping_goldhen_command_raw(4, (uintptr_t)&source, &carry);
    if (carry || sourceStatus != 0 || source.pid != shellPid || !same_field(source.name, sizeof(source.name), "SceShellUI") || !same_field(source.titleId, sizeof(source.titleId), "NPXS20001")) {
        log_result(debugOut, "identity-rejected", -1);
        return NULL;
    }
    const int module = menu_module();
    volatile const ShellUpdateHookStats *hook = module_symbol(module, "g_shellUpdateHookStats");
    volatile const ShellMenuBridgeStats *menu = module_symbol(module, "g_shellMenuBridgeStats");
    HideFn hide = (HideFn)module_symbol(module, "shell_probe_request_bitmap_hide");
    RemoveFn remove = (RemoveFn)module_symbol(module, "shell_probe_remove_update_chain");
    void *callback = module_symbol(module, "shell_update_callback");
    if (!hook || !menu || !hide || !remove || !callback || !mapped_span(query, (uintptr_t)hook, sizeof(*hook), QueryRead) || !mapped_span(query, (uintptr_t)menu, sizeof(*menu), QueryRead) || !mapped_span(query, (uintptr_t)hide, 16u, QueryRead | QueryExec) || !mapped_span(query, (uintptr_t)remove, 16u, QueryRead | QueryExec) || !mapped_span(query, (uintptr_t)callback, 16u, QueryRead | QueryExec)) {
        log_result(debugOut, "module-rejected", -2);
        return NULL;
    }
    const uintptr_t entry = hook->entry;
    const uintptr_t originalTarget = hook->originalTarget;
    if (!mapped_span(query, entry, 16u, QueryRead | QueryExec) || !mapped_span(query, originalTarget, 16u, QueryRead | QueryExec) || hook->magic != UINT64_C(0x57494e5348554931) || menu->magic != UINT64_C(0x57534d454e553031) || hook->state != ShellStateInstalled || hook->everHooked != 1u || !entry_matches(entry, (uintptr_t)callback)) {
        log_result(debugOut, "ownership-rejected", -3);
        return NULL;
    }
    if (!hook->hideRequested) {
        const int result = hide();
        if (result != 0) {
            log_result(debugOut, "hide-request-failed", result);
            return NULL;
        }
    }
    int hidden = 0;
    for (int attempt = 0; attempt < HidePollCount; ++attempt) {
        if (hook->state != ShellStateInstalled || hook->magic != UINT64_C(0x57494e5348554931) || !entry_matches(entry, (uintptr_t)callback)) {
            log_result(debugOut, "ownership-lost", -4);
            return NULL;
        }
        if (!hook->hideRequested && hook->lastBitmapResult == 0) {
            hidden = 1;
            break;
        }
        if (sleepMicroseconds(HidePollMicroseconds) != 0) {
            log_result(debugOut, "hide-sleep-failed", -5);
            return NULL;
        }
    }
    if (!hidden) {
        log_result(debugOut, "hide-timeout", -6);
        return NULL;
    }
    const int result = remove();
    if (result == 0 && hook->state == ShellStateRestored && entry_matches(entry, originalTarget)) log_result(debugOut, "restored", result);
    else log_result(debugOut, "restore-unconfirmed", result);
    return NULL;
}
