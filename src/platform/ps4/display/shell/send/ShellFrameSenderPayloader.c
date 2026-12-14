#include "FramePattern.h"
#include "../load/ShellLoadPolicy.h"
#include "../../../GoldhenCommand.h"

#include <stddef.h>
#include <stdint.h>

#ifndef WINSHIPPING_EXPECTED_SOURCE_PID
#error Set WINSHIPPING_EXPECTED_SOURCE_PID to the current ScePartyDaemon PID
#endif

#ifndef WINSHIPPING_EXPECTED_SHELL_PID
#error Set WINSHIPPING_EXPECTED_SHELL_PID to the current SceShellUI PID
#endif

#if WINSHIPPING_EXPECTED_SOURCE_PID <= 0 || WINSHIPPING_EXPECTED_SHELL_PID <= 0 || WINSHIPPING_EXPECTED_SOURCE_PID > 2147483647 || WINSHIPPING_EXPECTED_SHELL_PID > 2147483647
#error Expected process PIDs must be positive 32-bit integers
#endif

enum { ModuleCapacity = 512, ProcessCapacity = 128, Ps4debugProcList = 257, Ps4debugProcCommand = 259, Ps4debugProcInfo = 8, Port = 35679, AfInet = 2, SockStream = 1, MsgDontWait = 0x80, FrameDelayMicroseconds = 500000 };

typedef struct ModuleInfo {
    size_t size;
    char name[32];
    char padding1[0xe0];
    void *codeBase;
    unsigned codeSize;
    void *dataBase;
    unsigned dataSize;
    char padding2[0x3c];
} ModuleInfo;

typedef struct LoopbackAddress {
    uint8_t length;
    uint8_t family;
    uint16_t port;
    uint32_t address;
    uint8_t padding[8];
} LoopbackAddress;

typedef int (*DebugOutFn)(int, const char *);
typedef int (*UsleepFn)(unsigned int);
typedef int (*NetSocketFn)(const char *, int, int, int);
typedef int (*NetConnectFn)(int, const LoopbackAddress *, int);
typedef int (*NetSendFn)(int, const void *, size_t, int);
typedef int (*NetCloseFn)(int);

typedef struct SenderFunctions {
    DebugOutFn debugOut;
    UsleepFn usleep;
    NetSocketFn socket;
    NetConnectFn connect;
    NetSendFn send;
    NetCloseFn close;
} SenderFunctions;

_Static_assert(sizeof(ModuleInfo) == 0x160, "PS4 module-info ABI changed");
_Static_assert(sizeof(LoopbackAddress) == 16, "PS4 socket-address ABI changed");

static int modules[ModuleCapacity];
static ShellLoadProcessEntry processes[ProcessCapacity];
static ShellSenderFrame frame;

void *memcpy(void *destination, const void *source, size_t count) {
    volatile uint8_t *output = destination;
    const volatile uint8_t *input = source;
    for (size_t index = 0; index < count; ++index) output[index] = input[index];
    return destination;
}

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

static int literal_matches(const char *text, const char *expected, size_t capacity) {
    for (size_t index = 0; index < capacity; ++index) {
        if (text[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

static int code_contains(const ModuleInfo *module, uintptr_t address) {
    const uintptr_t start = (uintptr_t)module->codeBase;
    return module->codeSize && address >= start && address - start < module->codeSize;
}

static int resolve_symbol(int module, const ModuleInfo *info, const char *name, void **output) {
    *output = NULL;
    if (ps4_syscall3(591, (uintptr_t)module, (uintptr_t)name, (uintptr_t)output) != 0 || !*output) return 0;
    return code_contains(info, (uintptr_t)*output);
}

static int resolve_functions(SenderFunctions *functions) {
    size_t count = 0;
    if (ps4_syscall3(592, (uintptr_t)modules, sizeof(modules), (uintptr_t)&count) != 0 || !count || count >= ModuleCapacity) return 0;
    unsigned netMatches = 0;
    unsigned kernelMatches = 0;
    for (size_t index = 0; index < count; ++index) {
        ModuleInfo info = {0};
        info.size = sizeof(info);
        if (ps4_syscall2(593, (uintptr_t)modules[index], (uintptr_t)&info) != 0 || info.size != sizeof(info)) continue;
        if (literal_matches(info.name, "libSceNet.sprx", sizeof(info.name))) {
            if (++netMatches != 1 || !resolve_symbol(modules[index], &info, "sceNetSocket", (void **)&functions->socket) || !resolve_symbol(modules[index], &info, "sceNetConnect", (void **)&functions->connect) || !resolve_symbol(modules[index], &info, "sceNetSend", (void **)&functions->send) || !resolve_symbol(modules[index], &info, "sceNetSocketClose", (void **)&functions->close)) return 0;
        }
        if (literal_matches(info.name, "libkernel_sys.sprx", sizeof(info.name))) {
            if (++kernelMatches != 1 || !resolve_symbol(modules[index], &info, "sceKernelDebugOutText", (void **)&functions->debugOut) || !resolve_symbol(modules[index], &info, "sceKernelUsleep", (void **)&functions->usleep)) return 0;
        }
    }
    return netMatches == 1 && kernelMatches == 1;
}

static int source_and_target_match(void) {
    unsigned char carry = 0;
    if (ps4_syscall0(20) != WINSHIPPING_EXPECTED_SOURCE_PID || winshipping_goldhen_command_raw(0, 0, &carry) != 0x100) return 0;
    ShellLoadSourceInfo source = {0};
    if (winshipping_goldhen_command_raw(4, (uintptr_t)&source, &carry) != 0 || carry || !shell_load_source_matches(&source, WINSHIPPING_EXPECTED_SOURCE_PID)) return 0;
    uint64_t count = 0;
    if (ps4_syscall2(Ps4debugProcList, 0, (uintptr_t)&count) != 0 || !count || count >= ProcessCapacity) return 0;
    const uint64_t expectedCount = count;
    if (ps4_syscall2(Ps4debugProcList, (uintptr_t)processes, (uintptr_t)&count) != 0 || count != expectedCount || !shell_load_unique_target(processes, (size_t)count, WINSHIPPING_EXPECTED_SHELL_PID)) return 0;
    ShellLoadTargetInfo target = {0};
    return ps4_syscall3(Ps4debugProcCommand, WINSHIPPING_EXPECTED_SHELL_PID, Ps4debugProcInfo, (uintptr_t)&target) == 0 && shell_load_target_matches(&target, WINSHIPPING_EXPECTED_SHELL_PID);
}

static int send_frame(NetSendFn send, int socket, const ShellSenderFrame *message) {
    const uint8_t *bytes = (const uint8_t *)message;
    size_t remaining = sizeof(*message);
    for (unsigned attempt = 0; remaining && attempt < 16; ++attempt) {
        const int sent = send(socket, bytes + sizeof(*message) - remaining, remaining, MsgDontWait);
        if (sent <= 0 || (size_t)sent > remaining) return 0;
        remaining -= (size_t)sent;
    }
    return remaining == 0;
}

__attribute__((section(".text.start"))) void *_start(void *unused) {
    (void)unused;
    if (!source_and_target_match()) return NULL;
    SenderFunctions functions = {0};
    if (!resolve_functions(&functions)) return NULL;
    const LoopbackAddress address = {sizeof(LoopbackAddress), AfInet, __builtin_bswap16(Port), __builtin_bswap32(UINT32_C(0x7f000001)), {0}};
    const int socket = functions.socket("winshipping-shell-test", AfInet, SockStream, 0);
    if (socket < 0) {
        functions.debugOut(0, "winshipping ShellUI sender: socket failed\n");
        return NULL;
    }
    if (functions.connect(socket, &address, sizeof(address)) != 0) {
        functions.debugOut(0, "winshipping ShellUI sender: receiver unavailable\n");
        functions.close(socket);
        return NULL;
    }
    for (unsigned index = 0; index < SHELL_SENDER_COUNT; ++index) {
        if (!source_and_target_match() || !shell_sender_make_frame(&frame, index) || winshipping_ps4_validate_raster_frame(&frame, sizeof(frame), index, NULL) != WINSHIPPING_PS4_RASTER_NONE || !send_frame(functions.send, socket, &frame)) {
            functions.debugOut(0, "winshipping ShellUI sender: frame transfer stopped\n");
            functions.close(socket);
            return NULL;
        }
        if (index + 1 < SHELL_SENDER_COUNT) functions.usleep(FrameDelayMicroseconds);
    }
    functions.debugOut(0, "winshipping ShellUI sender: eight frames sent\n");
    functions.close(socket);
    return NULL;
}
