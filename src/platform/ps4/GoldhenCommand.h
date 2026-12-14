#ifndef WINSHIPPING_PS4_GOLDHEN_COMMAND_H
#define WINSHIPPING_PS4_GOLDHEN_COMMAND_H

#include <stdint.h>

static inline long winshipping_goldhen_command_raw(uintptr_t command, uintptr_t data, unsigned char *carry) {
    long result;
    unsigned char failed;
    uintptr_t returnedNumber = 500;
    uintptr_t returnedCommand = command;
    uintptr_t returnedData = data;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(returnedNumber), "+S"(returnedCommand), "+d"(returnedData) : "a"(0) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    *carry = failed;
    return result;
}

static inline long winshipping_goldhen_command(uintptr_t command, uintptr_t data) {
    unsigned char carry = 0;
    const long result = winshipping_goldhen_command_raw(command, data, &carry);
    return carry ? -1 : result;
}

#endif
