#ifndef WINSHIPPING_PS4_SHELL_LOAD_POLICY_H
#define WINSHIPPING_PS4_SHELL_LOAD_POLICY_H

#include <stddef.h>
#include <stdint.h>

typedef struct ShellLoadSourceInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
    char version[6];
    uint64_t baseAddress;
} __attribute__((packed)) ShellLoadSourceInfo;

typedef struct ShellLoadProcessEntry {
    char name[32];
    int32_t pid;
} __attribute__((packed)) ShellLoadProcessEntry;

typedef struct ShellLoadTargetInfo {
    int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
} __attribute__((packed)) ShellLoadTargetInfo;

int shell_load_source_matches(const ShellLoadSourceInfo *source, int32_t expectedPid);
int32_t shell_load_find_unique_target(const ShellLoadProcessEntry *entries, size_t count);
int shell_load_unique_target(const ShellLoadProcessEntry *entries, size_t count, int32_t expectedPid);
int shell_load_target_matches(const ShellLoadTargetInfo *target, int32_t expectedPid);
int shell_load_result_valid(long status, unsigned char carry, uint64_t module);
int shell_unload_result_valid(long status, unsigned char carry, uint64_t result);

#endif
