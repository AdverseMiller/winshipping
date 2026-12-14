#include <assert.h>
#include <stdint.h>
#include <string.h>

#include <orbis/libkernel.h>

static _Alignas(64) uint8_t pinnedEntry[64];
static _Alignas(0x4000) uint8_t protectionPage[0x4000];

typedef struct MonoThread { int value; } MonoThread;

static MonoThread mainThreadFixture;
static MonoThread otherThread;
static MonoThread *currentThread = &mainThreadFixture;
static int originalCalls;
static int bitmapCalls;
static int bitmapResult;
static int hideCalls;
static int receiverCalls;
static int receiverActive;
static int mprotectCalls;
static int protectionMode;
static int reportedProtection = ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC;
static int shortWritable;
static int shortMprotectCalls;
static uintptr_t resolvedEntry;
static uint64_t clockTime;
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT
static int maxProtectCalls;
static int maxProtectRaiseFails;
static int maxProtectRaiseNoEffect;
static int maxProtectRestoreFails;
#endif

#include "../src/platform/ps4/display/shell/ShellUpdateInstall.c"

MonoThread *mono_thread_current(void) { return currentThread; }
MonoThread *mono_thread_get_main(void) { return &mainThreadFixture; }
int shell_target_is_shellui(void) { return 1; }
int shell_receiver_is_active(void) { return receiverActive; }
int shell_bitmap_is_active(void) { return bitmapCalls != hideCalls; }
int shell_receiver_update_on_ui_thread(void) { assert(shell_update_hook_is_ui_thread()); ++receiverCalls; return 17; }
int shell_probe_show_bitmap_on_ui_thread(void) { assert(shell_update_hook_is_ui_thread()); ++bitmapCalls; return bitmapResult; }
int shell_probe_hide_bitmap_on_ui_thread(void) { assert(shell_update_hook_is_ui_thread()); ++hideCalls; return 0; }
void shell_log_number(const char *prefix, int number) { assert(prefix && (number == 0 || number == SHELL_BITMAP_ROOT_UNAVAILABLE)); }
int shell_probe_resolve_update_entry(uintptr_t *entry) { *entry = resolvedEntry; return 0; }
int32_t sceKernelQueryMemoryProtection(void *address, void **begin, void **end, int32_t *protection) {
    const uintptr_t callbackPage = (uintptr_t)&shell_update_callback & ~(uintptr_t)0x3fff;
    if ((uintptr_t)address >= callbackPage && (uintptr_t)address < callbackPage + 0x4000u) { *begin = (void *)callbackPage; *end = (void *)(callbackPage + 0x4000u); *protection = ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC; return 0; }
    if (!protectionMode || (uintptr_t)address < (uintptr_t)protectionPage || (uintptr_t)address >= (uintptr_t)protectionPage + sizeof(protectionPage)) return -1;
    *begin = protectionPage;
    *end = protectionPage + sizeof(protectionPage);
    *protection = reportedProtection;
    return 0;
}
int32_t sceKernelMprotect(const void *address, size_t length, int protection) {
    ++mprotectCalls;
    if (!protectionMode) return -1;
    if (address == protectionPage) assert(length == sizeof(protectionPage));
    else {
        assert(address == protectionPage + 0x180 && length == 14);
        ++shortMprotectCalls;
        if (protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC) && shortWritable) reportedProtection = protection;
        if (protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) reportedProtection = protection;
    }
    assert(protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC) || protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC));
    return 0;
}
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT
int shell_ps4debug_max_protect(uintptr_t address, size_t length, int protection) {
    assert(address == (uintptr_t)protectionPage && length == sizeof(protectionPage));
    assert(protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC) || protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC));
    ++maxProtectCalls;
    if (protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC) && maxProtectRestoreFails) return -3;
    if (protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC) && maxProtectRaiseFails) return -3;
    if (protection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC) && maxProtectRaiseNoEffect) return 0;
    reportedProtection = protection;
    return 0;
}
#endif
int32_t sceKernelUsleep(unsigned int microseconds) { (void)microseconds; return 0; }
uint64_t sceKernelGetProcessTime(void) { clockTime += 5; return clockTime; }
OrbisPthread scePthreadSelf(void) { return currentThread; }

static void original_update(void *application) { (void)application; ++originalCalls; }

int main(void) {
    static const uint8_t jumpPrefix[] = {0xff, 0x25, 0, 0, 0, 0};
    const uintptr_t wrongTarget = UINT64_C(0x9a000f161);
    memcpy(pinnedEntry, jumpPrefix, sizeof(jumpPrefix));
    memcpy(pinnedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, &wrongTarget, sizeof(wrongTarget));
    pinnedEntry[14] = 0x90;
    pinnedEntry[15] = 0x90;
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT
    assert(shell_probe_install_update_chain((uintptr_t)pinnedEntry + 32, UINT64_C(0x9a000f160)) == -4);
    assert(shell_probe_install_update_chain((uintptr_t)pinnedEntry, UINT64_C(0x9a000f161)) == -4);
    assert(g_shellUpdateHookStats.state == HookInert && g_shellUpdateHookStats.everHooked == 0);
#endif
    resolvedEntry = (uintptr_t)pinnedEntry + 32;
    assert(shell_probe_auto_install_update_chain() == -21);
    assert(mprotectCalls == 0 && g_shellUpdateHookStats.state == HookInert && g_shellUpdateHookStats.everHooked == 0);
    resolvedEntry = (uintptr_t)pinnedEntry;
    assert(shell_probe_auto_install_update_chain() == -24);
    assert(mprotectCalls == 0 && g_shellUpdateHookStats.state == HookInert && g_shellUpdateHookStats.everHooked == 0);
    uintptr_t observedTarget = 0;
    memcpy(&observedTarget, pinnedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, sizeof(observedTarget));
    assert(observedTarget == wrongTarget);

    protectionMode = 1;
    uint8_t *protectedEntry = protectionPage + 0x180;
    const uintptr_t oldTarget = UINT64_C(0x9a000f160);
    memcpy(protectedEntry, jumpPrefix, sizeof(jumpPrefix));
    memcpy(protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, &oldTarget, sizeof(oldTarget));
    protectedEntry[14] = 0x90;
    protectedEntry[15] = 0x90;
    assert(swap_checked((uintptr_t)protectedEntry, oldTarget, UINT64_C(0x9a000f170)) == (WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT ? -15 : -5));
    assert(g_shellUpdateProtectionTrace.magic == UINT64_C(0x575350524f543031));
    assert(g_shellUpdateProtectionTrace.entry == (uintptr_t)protectedEntry && g_shellUpdateProtectionTrace.page == (uintptr_t)protectionPage);
    assert(g_shellUpdateProtectionTrace.beforeQueryStatus == 0 && g_shellUpdateProtectionTrace.beforeProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    assert(g_shellUpdateProtectionTrace.mprotectStatus == 0 && g_shellUpdateProtectionTrace.afterQueryStatus == 0 && g_shellUpdateProtectionTrace.afterProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    assert(g_shellUpdateProtectionTrace.restoreStatus == 0 && g_shellUpdateProtectionTrace.result == (WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT ? -15 : -5) && mprotectCalls == (WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT ? 4 : 2));
#if WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT
    assert(shortMprotectCalls == 2 && g_shellUpdateShortProtectionTrace.address == (uintptr_t)protectedEntry && g_shellUpdateShortProtectionTrace.length == 14);
    assert(g_shellUpdateShortProtectionTrace.mprotectStatus == 0 && g_shellUpdateShortProtectionTrace.afterQueryStatus == 0 && g_shellUpdateShortProtectionTrace.afterProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    assert(g_shellUpdateShortProtectionTrace.restoreStatus == 0 && g_shellUpdateShortProtectionTrace.result == -15);
    shortWritable = 1;
    assert(swap_checked((uintptr_t)protectedEntry, oldTarget, UINT64_C(0x9a000f170)) == 0);
    memcpy(&observedTarget, protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, sizeof(observedTarget));
    assert(observedTarget == UINT64_C(0x9a000f170) && reportedProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    assert(g_shellUpdateShortProtectionTrace.afterProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC) && g_shellUpdateShortProtectionTrace.restoreStatus == 0 && g_shellUpdateShortProtectionTrace.result == 0);
    memcpy(protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, &oldTarget, sizeof(oldTarget));
    g_shellUpdateHookStats.everHooked = 0;
#endif
    memcpy(&observedTarget, protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, sizeof(observedTarget));
    assert(observedTarget == oldTarget && g_shellUpdateHookStats.everHooked == 0);
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT
    maxProtectRaiseNoEffect = 1;
    assert(swap_checked_ps4debug((uintptr_t)protectedEntry, oldTarget, UINT64_C(0x9a000f170)) == -47);
    assert(g_shellUpdateMaxProtectionTrace.raiseStatus == 0 && g_shellUpdateMaxProtectionTrace.raisedProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    assert(g_shellUpdateMaxProtectionTrace.restoreStatus == 0 && g_shellUpdateMaxProtectionTrace.restoredProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    memcpy(&observedTarget, protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, sizeof(observedTarget));
    assert(observedTarget == oldTarget && g_shellUpdateHookStats.everHooked == 0);
    maxProtectRaiseNoEffect = 0;
    maxProtectRaiseFails = 1;
    assert(swap_checked_ps4debug((uintptr_t)protectedEntry, oldTarget, UINT64_C(0x9a000f170)) == -45);
    assert(g_shellUpdateMaxProtectionTrace.raiseStatus == -3 && g_shellUpdateMaxProtectionTrace.restoreStatus == 0);
    maxProtectRaiseFails = 0;
    assert(swap_checked_ps4debug((uintptr_t)protectedEntry, oldTarget, UINT64_C(0x9a000f170)) == 0);
    memcpy(&observedTarget, protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, sizeof(observedTarget));
    assert(observedTarget == UINT64_C(0x9a000f170) && reportedProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    assert(g_shellUpdateMaxProtectionTrace.raisedProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC) && g_shellUpdateMaxProtectionTrace.restoredProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC));
    memcpy(protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, &oldTarget, sizeof(oldTarget));
    g_shellUpdateHookStats.everHooked = 0;
    maxProtectRestoreFails = 1;
    assert(swap_checked_ps4debug((uintptr_t)protectedEntry, oldTarget, UINT64_C(0x9a000f170)) == -52);
    memcpy(&observedTarget, protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, sizeof(observedTarget));
    assert(observedTarget == UINT64_C(0x9a000f170) && reportedProtection == (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC) && g_shellUpdateHookStats.everHooked == 1);
    maxProtectRestoreFails = 0;
    memcpy(protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, &oldTarget, sizeof(oldTarget));
    reportedProtection = ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC;
    g_shellUpdateHookStats.everHooked = 0;
    assert(maxProtectCalls == 8);
    static const uint8_t goldhenPrefix[] = {0xf3, 0x0f, 0x1e, 0xfa, 0x51, 0x48, 0x8b, 0x05};
    static const uint8_t goldhenCall[] = {0xff, 0x50, 0x08};
    uint8_t *goldhenTarget = protectionPage + 0x300;
    memcpy(goldhenTarget, goldhenPrefix, sizeof(goldhenPrefix));
    memcpy(goldhenTarget + 12, goldhenCall, sizeof(goldhenCall));
    const uintptr_t dynamicTarget = (uintptr_t)goldhenTarget;
    memcpy(protectedEntry + SHELL_UPDATE_CHAIN_TARGET_OFFSET, &dynamicTarget, sizeof(dynamicTarget));
    resolvedEntry = (uintptr_t)protectedEntry;
    assert(shell_probe_auto_install_update_chain() == 0);
    assert(g_shellUpdateHookStats.entry == (uintptr_t)protectedEntry && g_shellUpdateHookStats.originalTarget == dynamicTarget && g_shellUpdateHookStats.state == HookInstalled);
    assert(shell_update_chain_validate(protectedEntry, (uintptr_t)protectedEntry, (uintptr_t)&shell_update_callback));
    assert(shell_probe_remove_update_chain() == 0);
    assert(shell_update_chain_validate(protectedEntry, (uintptr_t)protectedEntry, dynamicTarget));
#endif
    protectionMode = 0;

    g_shellUpdateHookStats.originalTarget = (uintptr_t)&original_update;
    g_shellUpdateHookStats.state = HookInstalled;
    g_shellUpdateHookStats.everHooked = 1;
    assert(shell_update_hook_is_active());
    assert(!shell_update_hook_has_ui_thread_proof());
    shell_update_callback();
    assert(originalCalls == 1 && bitmapCalls == 1 && hideCalls == 0);
    assert(g_shellUpdateHookStats.callbackCount == 1 && g_shellUpdateHookStats.mainThreadCallbacks == 1 && g_shellUpdateHookStats.firstImageAttempted == 1);
    assert(g_shellUpdateHookStats.lastBitmapResult == 0 && shell_update_hook_has_ui_thread_proof());
    assert(g_shellUpdateHookStats.activeCallbacks == 0 && !shell_update_hook_is_ui_thread());
    assert(g_shellUpdateHookStats.lastWinshippingMicroseconds == 5 && g_shellUpdateHookStats.uiCallbackDepth == 0);
    shell_update_callback();
    assert(originalCalls == 2 && bitmapCalls == 1);
    receiverActive = 1;
    shell_update_callback();
    assert(receiverCalls == 1 && g_shellUpdateHookStats.lastReceiverResult == 17 && g_shellUpdateHookStats.receiverCallbacks == 1);
    assert(shell_probe_request_bitmap_hide() == 0);
    receiverActive = 0;
    shell_update_callback();
    assert(hideCalls == 1 && g_shellUpdateHookStats.hideRequested == 0);
    currentThread = &otherThread;
    shell_update_callback();
    assert(originalCalls == 5 && g_shellUpdateHookStats.mainThreadCallbacks == 4 && bitmapCalls == 1);
    currentThread = &mainThreadFixture;
    g_shellUpdateHookStats.firstImageAttempted = 0;
    bitmapResult = SHELL_BITMAP_ROOT_UNAVAILABLE;
    shell_update_callback();
    assert(bitmapCalls == 2 && g_shellUpdateHookStats.firstImageAttempted == 0 && g_shellUpdateHookStats.lastBitmapResult == SHELL_BITMAP_ROOT_UNAVAILABLE);
    const uint64_t retryAfter = nextBitmapAttemptAfter;
    shell_update_callback();
    assert(bitmapCalls == 2 && nextBitmapAttemptAfter == retryAfter);
    clockTime = retryAfter;
    bitmapResult = 0;
    shell_update_callback();
    assert(bitmapCalls == 3 && g_shellUpdateHookStats.firstImageAttempted == 1 && g_shellUpdateHookStats.lastBitmapResult == 0);
    g_shellUpdateHookStats.state = HookRestored;
    assert(!shell_update_hook_has_ui_thread_proof() && shell_update_hook_is_active());
    return 0;
}
