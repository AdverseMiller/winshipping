#include "platform/ps4/identity_trace/IdentityTrace.c"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static int g_fakeGetterCalls;
static int g_alternateGetter;
static int g_fakeDlsymFailure;
static int g_fakeLoadCalls;

static int32_t fake_getter(void *output) {
    ++g_fakeGetterCalls;
    if (output) *(uint32_t *)output = 42u;
    return 0;
}

static int32_t fake_getter_alternate(void *output) {
    if (output) *(uint32_t *)output = 43u;
    return 0;
}

static int32_t fake_dlsym(int32_t handle, const char *symbol, void **address) {
    (void)handle;
    if (g_fakeDlsymFailure) return -7;
    if (!symbol || !address) return -1;
    *address = g_alternateGetter ? (void *)fake_getter_alternate : (void *)fake_getter;
    return 0;
}

static uint32_t fake_load(const char *path, size_t args, const void *argp, uint32_t flags, void *opt, void *res) {
    (void)path;
    (void)args;
    (void)argp;
    (void)flags;
    (void)opt;
    (void)res;
    ++g_fakeLoadCalls;
    return 12u;
}

int sys_sdk_proc_info(struct proc_info *info) { (void)info; return -1; }
int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection) { (void)address; (void)begin; (void)end; (void)protection; return -1; }
int32_t sceKernelGetModuleList(OrbisKernelModule *handles, size_t size, size_t *available) { (void)handles; (void)size; (void)available; return -1; }
int32_t sceKernelGetModuleInfo(OrbisKernelModule handle, OrbisKernelModuleInfo *info) { (void)handle; (void)info; return -1; }
int32_t sceKernelDebugOutText(int32_t type, const char *text) { (void)type; (void)text; return 0; }
uint64_t sceKernelGetProcessTime(void) { return 1u; }
int slot_patch_prepare(SlotPatch *patch, uintptr_t address, uint64_t expected, uint64_t replacement) { (void)patch; (void)address; (void)expected; (void)replacement; return -1; }
int slot_patch_install(SlotPatch *patch) { (void)patch; return -1; }
int slot_patch_restore(SlotPatch *patch) { (void)patch; return -1; }

int main(void) {
    g_identityTraceStats.originalDlsym = (uintptr_t)fake_dlsym;
    void *resolved = NULL;
    assert(dlsym_hook(0u, 1, "unrelated_symbol", &resolved) == 0);
    assert(g_identityTraceStats.dlsymCalls[0] == 1u && g_identityTraceStats.lookupAttempts[OpenPsId] == 0u);

    resolved = NULL;
    assert(dlsym_hook(0u, 1, "sceKernelGetOpenPsId", &resolved) == 0);
    assert(resolved == (void *)open_psid_hook);
    uint32_t output = 0;
    assert(((GetterFn)resolved)(&output) == 0);
    assert(output == 42u && g_fakeGetterCalls == 1);
    assert(g_identityTraceStats.lookupAttempts[OpenPsId] == 1u && g_identityTraceStats.lookupSuccesses[OpenPsId] == 1u && g_identityTraceStats.wrappedLookups[OpenPsId] == 1u);
    assert(g_identityTraceStats.getterCalls[OpenPsId] == 1u && g_identityTraceStats.getterSuccesses[OpenPsId] == 1u);

    g_alternateGetter = 1;
    resolved = NULL;
    assert(dlsym_hook(1u, 1, "sceKernelGetOpenPsId", &resolved) == 0);
    assert(resolved == (void *)fake_getter_alternate);
    assert(g_identityTraceStats.lastError == -20 && g_identityTraceStats.dlsymCalls[1] == 1u);

    resolved = NULL;
    assert(dlsym_hook(1u, 1, "sceKernelGetHwSerialNumber", &resolved) == 0);
    assert(resolved == (void *)fake_getter_alternate);
    assert(g_identityTraceStats.lookupAttempts[HwSerialNumber] == 1u && g_identityTraceStats.lookupSuccesses[HwSerialNumber] == 1u);

    g_fakeDlsymFailure = 1;
    resolved = NULL;
    assert(dlsym_hook(0u, 1, "sceKernelGetIdPs", &resolved) == -7);
    assert(g_identityTraceStats.lookupAttempts[IdPs] == 1u && g_identityTraceStats.lookupSuccesses[IdPs] == 0u && g_identityTraceStats.lastLookupResult[IdPs] == -7);

    g_identityTraceStats.originalLoad = (uintptr_t)fake_load;
    g_eosAttachState = 2u;
    assert(load_module_hook("test", 0, NULL, 0, NULL, NULL) == 12u);
    assert(g_fakeLoadCalls == 1 && g_identityTraceStats.moduleLoadCalls == 1u);
    return 0;
}
