#include "ShellLog.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>

void shell_log_number(const char *prefix, int value) {
    char line[192];
    size_t length = 0;
    if (!prefix) return;
    while (prefix[length] && length < sizeof(line) - 16) {
        line[length] = prefix[length];
        ++length;
    }
    if (prefix[length]) {
        sceKernelDebugOutText(0, "winshipping ShellUI log: message too long\n");
        return;
    }
    if (value < 0) line[length++] = '-';
    uint32_t magnitude = value < 0 ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
    char digits[10];
    size_t digitCount = 0;
    do {
        digits[digitCount++] = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude);
    while (digitCount) line[length++] = digits[--digitCount];
    line[length++] = '\n';
    line[length] = '\0';
    sceKernelDebugOutText(0, line);
}
