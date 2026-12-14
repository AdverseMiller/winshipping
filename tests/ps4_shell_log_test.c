#include "platform/ps4/display/shell/ShellLog.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

static char lastLine[192];

int32_t sceKernelDebugOutText(int32_t channel, const char *text, ...) {
    assert(channel == 0);
    assert(strlen(text) < sizeof(lastLine));
    strcpy(lastLine, text);
    return 0;
}

int main(void) {
    shell_log_number("show result=", 0);
    assert(strcmp(lastLine, "show result=0\n") == 0);
    shell_log_number("stop result=", 35679);
    assert(strcmp(lastLine, "stop result=35679\n") == 0);
    shell_log_number("hide result=", -11);
    assert(strcmp(lastLine, "hide result=-11\n") == 0);
    shell_log_number("boundary result=", INT_MIN);
    assert(strcmp(lastLine, "boundary result=-2147483648\n") == 0);
    char longPrefix[200];
    memset(longPrefix, 'x', sizeof(longPrefix) - 1);
    longPrefix[sizeof(longPrefix) - 1] = '\0';
    shell_log_number(longPrefix, 1);
    assert(strcmp(lastLine, "winshipping ShellUI log: message too long\n") == 0);
    return 0;
}
