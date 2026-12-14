#include "ShellSingleton.h"
#include "ShellLog.h"
#include "ShellUpdateHook.h"
#include "ShellMenuBridge.h"
#if WINSHIPPING_SHELL_TEXTURE_DIAG
#include "diag/RetainedTextureProbe.h"
#endif

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>

#ifndef WINSHIPPING_SHELL_MENU_MODE
#define WINSHIPPING_SHELL_MENU_MODE 0
#endif
#ifndef WINSHIPPING_SHELL_TEXTURE_DIAG
#define WINSHIPPING_SHELL_TEXTURE_DIAG 0
#endif

#if WINSHIPPING_SHELL_TEXTURE_DIAG
extern int shell_texture_diag_identity(void);

static int prior_texture_diag_is_restored(OrbisKernelModule module) {
    ShellUpdateHookStats *hook = NULL;
    ShellTextureDiagStats *diag = NULL;
    if (sceKernelDlsym(module, "g_shellUpdateHookStats", (void **)&hook) != 0 || sceKernelDlsym(module, "g_shellTextureDiagStats", (void **)&diag) != 0 || !hook || !diag) return 0;
    return hook->magic == UINT64_C(0x57494e5348554931) && diag->magic == UINT64_C(0x5753544558543031) && hook->state == 3 && hook->activeCallbacks == 0 && hook->hideRequested == 0 && diag->cleanupPending == 0 && diag->state >= 2;
}
#endif

#if WINSHIPPING_SHELL_MENU_MODE
extern int shell_menu_identity(void);

static int prior_menu_is_restored(OrbisKernelModule module) {
    ShellUpdateHookStats *hook = NULL;
    ShellMenuBridgeStats *menu = NULL;
    if (sceKernelDlsym(module, "g_shellUpdateHookStats", (void **)&hook) != 0 || sceKernelDlsym(module, "g_shellMenuBridgeStats", (void **)&menu) != 0 || !hook || !menu) return 0;
    return hook->magic == UINT64_C(0x57494e5348554931) && menu->magic == UINT64_C(0x57534d454e553031) && hook->state == 3 && hook->activeCallbacks == 0 && hook->hideRequested == 0 && menu->state == 0;
}
#endif

static int symbol_is_module_code(const OrbisKernelModuleInfo *info, uintptr_t symbol) {
    if (!info || info->size != sizeof(*info) || info->segmentCount == 0 || info->segmentCount > 4) return 0;
    for (uint32_t index = 0; index < info->segmentCount; ++index) {
        const OrbisKernelModuleSegmentInfo *segment = &info->segmentInfo[index];
        const uintptr_t start = (uintptr_t)segment->address;
        if ((segment->prot & ORBIS_KERNEL_PROT_CPU_EXEC) != 0 && symbol >= start && symbol - start < segment->size) return 1;
    }
    return 0;
}

int shell_probe_is_unique_instance(void) {
    void *codeBegin = NULL;
    void *codeEnd = NULL;
    int codeProtection = 0;
#if WINSHIPPING_SHELL_TEXTURE_DIAG
    const uintptr_t ownSymbol = (uintptr_t)&shell_texture_diag_identity;
    const char *symbolName = "shell_texture_diag_identity";
#elif WINSHIPPING_SHELL_MENU_MODE
    const uintptr_t ownSymbol = (uintptr_t)&shell_menu_identity;
    const char *symbolName = "shell_menu_identity";
#else
    const uintptr_t ownSymbol = (uintptr_t)&shell_probe_identity;
    const char *symbolName = "shell_probe_identity";
#endif
    const int codeStatus = sceKernelQueryMemoryProtection((void *)ownSymbol, &codeBegin, &codeEnd, &codeProtection);
    if (codeStatus != 0 || (uintptr_t)codeBegin > ownSymbol || (uintptr_t)codeEnd <= ownSymbol || (codeProtection & ORBIS_KERNEL_PROT_CPU_EXEC) == 0) {
        shell_log_number("winshipping ShellUI widget probe: own code protection status=", codeStatus);
        return 0;
    }
    OrbisKernelModule modules[512] = {0};
    size_t count = 0;
    const size_t capacity = sizeof(modules) / sizeof(modules[0]);
    const int listStatus = sceKernelGetModuleList(modules, sizeof(modules), &count);
    if (listStatus != 0) {
        shell_log_number("winshipping ShellUI widget probe: module list status=", listStatus);
        return 0;
    }
    if (count == 0 || count >= capacity) {
        shell_log_number("winshipping ShellUI widget probe: module list count=", (int)count);
        return 0;
    }
    size_t selfCount = 0;
    for (size_t index = 0; index < count; ++index) {
        void *resolved = NULL;
        if (sceKernelDlsym(modules[index], symbolName, &resolved) != 0) continue;
        if (!resolved) {
            shell_log_number("winshipping ShellUI widget probe: null exported symbol module=", (int)modules[index]);
            return 0;
        }
        OrbisKernelModuleInfo info = {0};
        info.size = sizeof(info);
        const int infoStatus = sceKernelGetModuleInfo(modules[index], &info);
        if (infoStatus != 0) {
            shell_log_number("winshipping ShellUI widget probe: module info status=", infoStatus);
            return 0;
        }
        if (!symbol_is_module_code(&info, (uintptr_t)resolved)) {
            shell_log_number("winshipping ShellUI widget probe: symbol outside executable module=", (int)modules[index]);
            return 0;
        }
        if ((uintptr_t)resolved != ownSymbol) {
#if WINSHIPPING_SHELL_TEXTURE_DIAG
            if (prior_texture_diag_is_restored(modules[index])) continue;
#elif WINSHIPPING_SHELL_MENU_MODE
            if (prior_menu_is_restored(modules[index])) continue;
#endif
            shell_log_number("winshipping ShellUI widget probe: duplicate module=", (int)modules[index]);
            return 0;
        }
        ++selfCount;
    }
    if (selfCount > 1) {
        shell_log_number("winshipping ShellUI widget probe: self matches=", (int)selfCount);
        return 0;
    }
    if (selfCount == 0) shell_log_number("winshipping ShellUI widget probe: self absent during start, matches=", 0);
    return 1;
}
