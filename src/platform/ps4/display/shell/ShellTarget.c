#include "ShellTarget.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <GoldHEN.h>

static int equals_field(const char *field, size_t capacity, const char *expected) {
    const size_t length = strlen(expected);
    return length < capacity && memcmp(field, expected, length) == 0 && field[length] == '\0';
}

int shell_target_is_shellui(void) {
    struct proc_info info = {0};
    if (sys_sdk_proc_info(&info) != 0) return 0;
    return equals_field(info.name, sizeof(info.name), "SceShellUI") && equals_field(info.titleid, sizeof(info.titleid), "NPXS20001");
}
