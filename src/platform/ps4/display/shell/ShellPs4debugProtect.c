#include "ShellPs4debugProtect.h"
#include "ShellTarget.h"

#include <stdint.h>

enum { Ps4debugProcCommand = 259, Ps4debugProtectCommand = 3 };

typedef struct ShellPs4debugProtectArgs {
    uint64_t address;
    uint64_t length;
    uint64_t protection;
} __attribute__((packed)) ShellPs4debugProtectArgs;

_Static_assert(sizeof(ShellPs4debugProtectArgs) == 24, "ps4debug protection ABI changed");

static long ps4_syscall0(long number) {
    long result;
    unsigned char carry;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry) : "a"(number) : "rcx", "rdx", "rdi", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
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

int shell_ps4debug_max_protect(uintptr_t address, size_t length, int protection) {
    const long pid = ps4_syscall0(20);
    if (pid <= 0 || pid > INT32_MAX || !shell_target_is_shellui()) return -1;
    if (address < 0x10000u || (address & 0x3fffu) != 0 || length != 0x4000u || address > UINTPTR_MAX - length || (protection != 5 && protection != 7)) return -2;
    ShellPs4debugProtectArgs args = {(uint64_t)address, (uint64_t)length, (uint64_t)protection};
    const long status = ps4_syscall3(Ps4debugProcCommand, (uintptr_t)pid, Ps4debugProtectCommand, (uintptr_t)&args);
    return status == 0 ? 0 : -3;
}
