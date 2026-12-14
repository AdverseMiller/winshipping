#include "HookSafety.h"

#include <GoldHEN.h>

#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define RESOLVE_PUBLIC __attribute__((visibility("default")))

int32_t sceGnmSubmitAndFlipCommandBuffers(uint32_t count, void *dcb[], uint32_t *dcbBytes, void *ccb[], uint32_t *ccbBytes, uint32_t handle, uint32_t index, uint32_t mode, int64_t flipArg);

RESOLVE_PUBLIC const char *g_pluginName = "winshipping_videoout_resolve";
RESOLVE_PUBLIC const char *g_pluginDesc = "Read-only target VideoOut import resolution";
RESOLVE_PUBLIC const char *g_pluginAuth = "Winshipping";
RESOLVE_PUBLIC uint32_t g_pluginVersion = 0x00000100;

RESOLVE_PUBLIC int plugin_load(void);

static void write_target(FILE *file, const char *name, uint64_t target, uint64_t self) {
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    const int32_t result = sceKernelQueryMemoryProtection((void *)(uintptr_t)target, &begin, &end, &protection);
    const int readable = result >= 0 && (protection & ORBIS_KERNEL_PROT_CPU_READ) && (uintptr_t)begin <= target && (uintptr_t)end > target && (uintptr_t)end - target >= 32u;
    const int external = hook_target_external(target, self);
    fprintf(file, "TARGET name=%s address=0x%" PRIx64 " query_rc=%" PRId32 " map_begin=0x%" PRIxPTR " map_end=0x%" PRIxPTR " protection=0x%" PRIx32 " external_mapping=%d safe_prologue=%d bytes=", name, target, result, (uintptr_t)begin, (uintptr_t)end, (uint32_t)protection, external, readable && external && hook_prologue_safe(target));
    if (readable) {
        const uint8_t *bytes = (const uint8_t *)(uintptr_t)target;
        for (unsigned index = 0; index < 32u; ++index) fprintf(file, "%02x", bytes[index]);
    } else {
        fputs("unreadable", file);
    }
    fputc('\n', file);
}

RESOLVE_PUBLIC int plugin_load(void) {
    struct proc_info info = {0};
    if (sys_sdk_proc_info(&info) != 0 || memcmp(info.titleid, "CUSA07022", 9) != 0 || info.titleid[9] != '\0' || memcmp(info.version, "05.28", 5) != 0 || info.version[5] != '\0') return 0;
    char path[160];
    FILE *file = NULL;
    const long long epoch = (long long)time(NULL);
    for (unsigned suffix = 0; suffix < 64u; ++suffix) {
        snprintf(path, sizeof(path), "/data/winshipping-videoout-resolve-CUSA07022-%d-%lld-%u.log", info.pid, epoch, suffix);
        file = fopen(path, "wx");
        if (file) break;
    }
    if (!file) return -1;
    fprintf(file, "RESOLVE_BEGIN title=%.9s version=%.6s pid=%d image_base=0x%" PRIx64 " log=%s no_hooks=1 no_draw=1\n", info.titleid, info.version, info.pid, info.base_address, path);
    const uint64_t self = (uint64_t)(uintptr_t)plugin_load;
    write_target(file, "sceVideoOutRegisterBuffers", (uint64_t)(uintptr_t)sceVideoOutRegisterBuffers, self);
    write_target(file, "sceVideoOutUnregisterBuffers", (uint64_t)(uintptr_t)sceVideoOutUnregisterBuffers, self);
    write_target(file, "sceVideoOutSubmitFlip", (uint64_t)(uintptr_t)sceVideoOutSubmitFlip, self);
    write_target(file, "sceGnmSubmitAndFlipCommandBuffers", (uint64_t)(uintptr_t)sceGnmSubmitAndFlipCommandBuffers, self);
    fputs("RESOLVE_END\n", file);
    fclose(file);
    return 0;
}

RESOLVE_PUBLIC int plugin_unload(void) { return 0; }

int module_start(size_t argc, const void *args) {
    (void)argc;
    (void)args;
    return 0;
}

int module_stop(size_t argc, const void *args) {
    (void)argc;
    (void)args;
    return 0;
}
