#include "SlotPatch.h"

#include <stdint.h>

#include <GoldHEN.h>

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define TRACE_PUBLIC __attribute__((visibility("default")))
#define EBOOT_DLSYM_SLOT_RVA 0x10cae010u
#define EBOOT_LOAD_SLOT_RVA 0x10cae060u
#define EOS_DLSYM_SLOT_RVA 0x169f2a8u
#define EOS_FALLBACK_BASE 0x802bc000u
#define EOS_SIGNATURE_RVA 0x2000u
#define EXPECTED_DLSYM_TARGET 0x80002c710u
#define EXPECTED_LOAD_TARGET 0x80002bb00u
#define IDENTITY_API_COUNT 4u
#define GETTER_API_COUNT 3u

typedef int32_t (*DlsymFn)(int32_t, const char *, void **);
typedef uint32_t (*LoadModuleFn)(const char *, size_t, const void *, uint32_t, void *, void *);
typedef int32_t (*GetterFn)(void *);

enum IdentityApi { OpenPsId, IdPs, OpenPsIdForSystem, HwSerialNumber };

typedef struct IdentityTraceStats {
    uint32_t abiVersion;
    uint32_t phase;
    uint32_t installedMask;
    int32_t lastError;
    uint64_t dlsymCalls[2];
    uint64_t moduleLoadCalls;
    uint64_t lookupAttempts[IDENTITY_API_COUNT];
    uint64_t lookupSuccesses[IDENTITY_API_COUNT];
    uint64_t wrappedLookups[GETTER_API_COUNT];
    uint64_t getterCalls[GETTER_API_COUNT];
    uint64_t getterSuccesses[GETTER_API_COUNT];
    int32_t lastLookupResult[IDENTITY_API_COUNT];
    int32_t lastGetterResult[GETTER_API_COUNT];
    uint64_t ebootBase;
    uint64_t eosBase;
    uint64_t ebootDlsymSlot;
    uint64_t ebootLoadSlot;
    uint64_t eosDlsymSlot;
    uint64_t originalDlsym;
    uint64_t originalLoad;
    uint64_t eosAttachedAtUs;
} IdentityTraceStats;

TRACE_PUBLIC const char *g_pluginName = "winshipping_identity_call_trace";
TRACE_PUBLIC const char *g_pluginDesc = "Title import-slot identity lookup and call counters";
TRACE_PUBLIC const char *g_pluginAuth = "Winshipping";
TRACE_PUBLIC uint32_t g_pluginVersion = 0x00000200;
TRACE_PUBLIC IdentityTraceStats g_identityTraceStats;

static const char *const g_apiNames[IDENTITY_API_COUNT] = {"sceKernelGetOpenPsId", "sceKernelGetIdPs", "sceKernelGetOpenPsIdForSystem", "sceKernelGetHwSerialNumber"};
static const uint8_t g_eosSignature[32] = {0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x18, 0x48, 0x8b, 0x05, 0xbb, 0xcb, 0x69, 0x01, 0x49, 0x89, 0xd7, 0x49, 0x89, 0xfe, 0x49, 0x89, 0xf4, 0x31, 0xdb};
static SlotPatch g_ebootDlsymPatch;
static SlotPatch g_ebootLoadPatch;
static SlotPatch g_eosDlsymPatch;
static uintptr_t g_originalGetters[GETTER_API_COUNT];
static uint32_t g_eosAttachState;

static void trace_log(const char *stage, uint64_t value, int32_t status) {
    char line[168];
    const int length = snprintf(line, sizeof(line), "winshipping identity trace: %s value=0x%llx status=%d\n", stage, (unsigned long long)value, status);
    if (length > 0 && (size_t)length < sizeof(line)) sceKernelDebugOutText(0, line);
}

static int mapped_protection(uintptr_t address, size_t length, int32_t required) {
    void *begin = NULL;
    void *end = NULL;
    int32_t protection = 0;
    if (sceKernelQueryMemoryProtection((void *)address, &begin, &end, &protection) < 0) return 0;
    if ((uintptr_t)begin > address || (uintptr_t)end <= address || length > (uintptr_t)end - address) return 0;
    return protection == required;
}

static int identity_api(const char *symbol) {
    if (!symbol) return -1;
    for (unsigned index = 0; index < IDENTITY_API_COUNT; ++index) {
        if (strcmp(symbol, g_apiNames[index]) == 0) return (int)index;
    }
    return -1;
}

static void record_getter(unsigned api, int32_t result) {
    const uint64_t count = __atomic_add_fetch(&g_identityTraceStats.getterCalls[api], 1u, __ATOMIC_RELAXED);
    if (result == 0) __atomic_add_fetch(&g_identityTraceStats.getterSuccesses[api], 1u, __ATOMIC_RELAXED);
    __atomic_store_n(&g_identityTraceStats.lastGetterResult[api], result, __ATOMIC_RELAXED);
    trace_log(g_apiNames[api], count, result);
}

static int32_t call_getter(unsigned api, void *output) {
    const uintptr_t target = __atomic_load_n(&g_originalGetters[api], __ATOMIC_ACQUIRE);
    if (!target) return (int32_t)0x80020016u;
    const int32_t result = ((GetterFn)target)(output);
    record_getter(api, result);
    return result;
}

static __attribute__((force_align_arg_pointer)) int32_t open_psid_hook(void *output) { return call_getter(OpenPsId, output); }
static __attribute__((force_align_arg_pointer)) int32_t idps_hook(void *output) { return call_getter(IdPs, output); }
static __attribute__((force_align_arg_pointer)) int32_t system_open_psid_hook(void *output) { return call_getter(OpenPsIdForSystem, output); }

static uintptr_t getter_wrapper(unsigned api) {
    if (api == OpenPsId) return (uintptr_t)open_psid_hook;
    if (api == IdPs) return (uintptr_t)idps_hook;
    if (api == OpenPsIdForSystem) return (uintptr_t)system_open_psid_hook;
    return 0;
}

static int32_t dlsym_hook(unsigned source, int32_t handle, const char *symbol, void **address) {
    const DlsymFn original = (DlsymFn)(uintptr_t)g_identityTraceStats.originalDlsym;
    __atomic_add_fetch(&g_identityTraceStats.dlsymCalls[source], 1u, __ATOMIC_RELAXED);
    const int api = identity_api(symbol);
    if (api >= 0) __atomic_add_fetch(&g_identityTraceStats.lookupAttempts[api], 1u, __ATOMIC_RELAXED);
    const int32_t result = original(handle, symbol, address);
    if (api < 0) return result;
    __atomic_store_n(&g_identityTraceStats.lastLookupResult[api], result, __ATOMIC_RELAXED);
    if (result == 0 && address && *address) __atomic_add_fetch(&g_identityTraceStats.lookupSuccesses[api], 1u, __ATOMIC_RELAXED);
    if (result == 0 && address && *address && (unsigned)api < GETTER_API_COUNT) {
        const uintptr_t resolved = (uintptr_t)*address;
        const uintptr_t wrapper = getter_wrapper((unsigned)api);
        uintptr_t expected = 0;
        __atomic_compare_exchange_n(&g_originalGetters[api], &expected, resolved, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
        if (__atomic_load_n(&g_originalGetters[api], __ATOMIC_ACQUIRE) == resolved && resolved != wrapper) {
            *address = (void *)wrapper;
            __atomic_add_fetch(&g_identityTraceStats.wrappedLookups[api], 1u, __ATOMIC_RELAXED);
        } else {
            g_identityTraceStats.lastError = -20 - api;
        }
    }
    trace_log(g_apiNames[api], source, result);
    return result;
}

static __attribute__((force_align_arg_pointer)) int32_t eboot_dlsym_hook(int32_t handle, const char *symbol, void **address) { return dlsym_hook(0u, handle, symbol, address); }
static __attribute__((force_align_arg_pointer)) int32_t eos_dlsym_hook(int32_t handle, const char *symbol, void **address) { return dlsym_hook(1u, handle, symbol, address); }

static int valid_eos_base(uintptr_t base) {
    if (!base || !mapped_protection(base + EOS_SIGNATURE_RVA, sizeof(g_eosSignature), ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return 0;
    return memcmp((const void *)(base + EOS_SIGNATURE_RVA), g_eosSignature, sizeof(g_eosSignature)) == 0;
}

static uintptr_t find_eos_base(void) {
    OrbisKernelModule handles[256] = {0};
    size_t available = 0;
    if (sceKernelGetModuleList(handles, sizeof(handles), &available) == 0 && available <= 256u) {
        for (size_t index = 0; index < available; ++index) {
            OrbisKernelModuleInfo info = {0};
            info.size = sizeof(info);
            if (sceKernelGetModuleInfo(handles[index], &info) != 0) continue;
            info.name[sizeof(info.name) - 1u] = '\0';
            if (!strstr(info.name, "eossdk-ps4-shipping.prx") || info.segmentCount == 0u || info.segmentCount > 4u) continue;
            const uintptr_t base = (uintptr_t)info.segmentInfo[0].address;
            if (valid_eos_base(base)) return base;
        }
    }
    if (valid_eos_base(EOS_FALLBACK_BASE)) return EOS_FALLBACK_BASE;
    return 0;
}

static void try_attach_eos(void) {
    uint32_t expectedState = 0u;
    if (!__atomic_compare_exchange_n(&g_eosAttachState, &expectedState, 1u, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return;
    const uintptr_t base = find_eos_base();
    if (!base) {
        __atomic_store_n(&g_eosAttachState, 0u, __ATOMIC_RELEASE);
        return;
    }
    const uintptr_t slot = base + EOS_DLSYM_SLOT_RVA;
    const int prepared = slot_patch_prepare(&g_eosDlsymPatch, slot, g_identityTraceStats.originalDlsym, (uintptr_t)eos_dlsym_hook);
    const int installed = prepared == 0 ? slot_patch_install(&g_eosDlsymPatch) : prepared;
    if (installed == 0) {
        g_identityTraceStats.eosBase = base;
        g_identityTraceStats.eosDlsymSlot = slot;
        g_identityTraceStats.eosAttachedAtUs = sceKernelGetProcessTime();
        __atomic_or_fetch(&g_identityTraceStats.installedMask, 4u, __ATOMIC_RELEASE);
        g_identityTraceStats.phase = 3u;
        __atomic_store_n(&g_eosAttachState, 2u, __ATOMIC_RELEASE);
        trace_log("eos-attached", slot, 0);
        return;
    }
    g_identityTraceStats.lastError = installed;
    if (g_eosDlsymPatch.installed) __atomic_or_fetch(&g_identityTraceStats.installedMask, 4u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_eosAttachState, 3u, __ATOMIC_RELEASE);
    trace_log("eos-attach-failed", slot, installed);
}

static __attribute__((force_align_arg_pointer)) uint32_t load_module_hook(const char *path, size_t args, const void *argp, uint32_t flags, void *opt, void *res) {
    const LoadModuleFn original = (LoadModuleFn)(uintptr_t)g_identityTraceStats.originalLoad;
    __atomic_add_fetch(&g_identityTraceStats.moduleLoadCalls, 1u, __ATOMIC_RELAXED);
    const uint32_t result = original(path, args, argp, flags, opt, res);
    if ((int32_t)result >= 0 && __atomic_load_n(&g_eosAttachState, __ATOMIC_ACQUIRE) == 0u) try_attach_eos();
    return result;
}

TRACE_PUBLIC __attribute__((force_align_arg_pointer)) int plugin_load(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    struct proc_info info = {0};
    g_identityTraceStats.abiVersion = 2u;
    g_identityTraceStats.phase = 1u;
    if (sys_sdk_proc_info(&info) != 0 || memcmp(info.titleid, "CUSA07022", 9u) != 0 || info.titleid[9] != '\0' || memcmp(info.version, "05.28", 5u) != 0 || info.version[5] != '\0') return 0;
    g_identityTraceStats.ebootBase = info.base_address;
    g_identityTraceStats.ebootDlsymSlot = info.base_address + EBOOT_DLSYM_SLOT_RVA;
    g_identityTraceStats.ebootLoadSlot = info.base_address + EBOOT_LOAD_SLOT_RVA;
    g_identityTraceStats.originalDlsym = EXPECTED_DLSYM_TARGET;
    g_identityTraceStats.originalLoad = EXPECTED_LOAD_TARGET;
    int status = slot_patch_prepare(&g_ebootDlsymPatch, g_identityTraceStats.ebootDlsymSlot, EXPECTED_DLSYM_TARGET, (uintptr_t)eboot_dlsym_hook);
    if (status == 0) status = slot_patch_prepare(&g_ebootLoadPatch, g_identityTraceStats.ebootLoadSlot, EXPECTED_LOAD_TARGET, (uintptr_t)load_module_hook);
    if (status == 0) status = slot_patch_install(&g_ebootDlsymPatch);
    if (status == 0) {
        g_identityTraceStats.installedMask |= 1u;
        status = slot_patch_install(&g_ebootLoadPatch);
    }
    if (status == 0) {
        g_identityTraceStats.installedMask |= 2u;
        g_identityTraceStats.phase = 2u;
        trace_log("eboot-attached", g_identityTraceStats.ebootDlsymSlot, 0);
        try_attach_eos();
        return 0;
    }
    if (g_ebootLoadPatch.installed && slot_patch_restore(&g_ebootLoadPatch) != 0) g_identityTraceStats.installedMask |= 2u;
    if (g_ebootDlsymPatch.installed && slot_patch_restore(&g_ebootDlsymPatch) != 0) g_identityTraceStats.installedMask |= 1u;
    g_identityTraceStats.installedMask = (g_ebootDlsymPatch.installed ? 1u : 0u) | (g_ebootLoadPatch.installed ? 2u : 0u);
    g_identityTraceStats.lastError = status;
    g_identityTraceStats.phase = 4u;
    trace_log("eboot-attach-failed", g_identityTraceStats.ebootDlsymSlot, status);
    return 0;
}

TRACE_PUBLIC int plugin_unload(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    return g_ebootDlsymPatch.installed || g_ebootLoadPatch.installed || g_eosDlsymPatch.installed ? -1 : 0;
}

int module_start(size_t argc, const void *argv) {
    (void)argc;
    (void)argv;
    return 0;
}

int module_stop(size_t argc, const void *argv) {
    (void)argc;
    (void)argv;
    return g_ebootDlsymPatch.installed || g_ebootLoadPatch.installed || g_eosDlsymPatch.installed ? -1 : 0;
}
