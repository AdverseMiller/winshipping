#include "ShellLoadPolicy.h"

#include <limits.h>

static int matches_literal(const char *actual, const char *expected, size_t capacity) {
    if (!actual || !expected) return 0;
    for (size_t index = 0; index < capacity; ++index) {
        if (actual[index] != expected[index]) return 0;
        if (!expected[index]) return 1;
    }
    return 0;
}

int shell_load_source_matches(const ShellLoadSourceInfo *source, int32_t expectedPid) {
    return source && expectedPid > 0 && source->pid == expectedPid && matches_literal(source->name, "ScePartyDaemon", sizeof(source->name)) && matches_literal(source->titleId, "NPXS21002", sizeof(source->titleId));
}

int32_t shell_load_find_unique_target(const ShellLoadProcessEntry *entries, size_t count) {
    if (!entries || !count || count > 128u) return 0;
    int32_t selected = 0;
    for (size_t index = 0; index < count; ++index) {
        if (!matches_literal(entries[index].name, "SceShellUI", sizeof(entries[index].name))) continue;
        if (entries[index].pid <= 0 || selected) return 0;
        selected = entries[index].pid;
    }
    return selected;
}

int shell_load_unique_target(const ShellLoadProcessEntry *entries, size_t count, int32_t expectedPid) {
    return expectedPid > 0 && shell_load_find_unique_target(entries, count) == expectedPid;
}

int shell_load_target_matches(const ShellLoadTargetInfo *target, int32_t expectedPid) {
    return target && expectedPid > 0 && target->pid == expectedPid && matches_literal(target->name, "SceShellUI", sizeof(target->name)) && matches_literal(target->titleId, "NPXS20001", sizeof(target->titleId));
}

int shell_load_result_valid(long status, unsigned char carry, uint64_t module) { return !carry && status == 0 && module > 0u && module <= INT32_MAX; }

int shell_unload_result_valid(long status, unsigned char carry, uint64_t result) { return !carry && status == 0 && result == 0u; }
