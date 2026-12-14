#include "ShellUpdateHook.h"
#include "ShellUpdateChain.h"
#if !WINSHIPPING_SHELL_MENU_MODE && !WINSHIPPING_SHELL_TEXTURE_DIAG
#include "FrameReceiver.h"
#endif
#if WINSHIPPING_SHELL_TEXTURE_DIAG
#include "diag/RetainedTextureProbe.h"
#endif
#include "PuiBitmap.h"
#include "ShellTarget.h"
#include "ShellLog.h"
#include "ShellPs4debugProtect.h"
#include "ShellMenuBridge.h"

#include <orbis/libkernel.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifndef WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT
#define WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT 0
#endif
#ifndef WINSHIPPING_SHELL_PS4DEBUG_PROTECT
#define WINSHIPPING_SHELL_PS4DEBUG_PROTECT 0
#endif
#ifndef WINSHIPPING_SHELL_MENU_MODE
#define WINSHIPPING_SHELL_MENU_MODE 0
#endif
#ifndef WINSHIPPING_SHELL_TEXTURE_DIAG
#define WINSHIPPING_SHELL_TEXTURE_DIAG 0
#endif
#if WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT != 0 && WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT != 1
#error WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT must be 0 or 1
#endif
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT != 0 && WINSHIPPING_SHELL_PS4DEBUG_PROTECT != 1
#error WINSHIPPING_SHELL_PS4DEBUG_PROTECT must be 0 or 1
#endif
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT && WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT
#error Select exactly one ShellUI protection experiment
#endif

typedef struct MonoThread MonoThread;
extern MonoThread *mono_thread_current(void);
extern MonoThread *mono_thread_get_main(void);

enum { HookInert = 0, HookChanging = 1, HookInstalled = 2, HookRestored = 3, HookFault = 4, UpdatePrefixLength = 16, PageSize = 0x4000, GoldhenJumpLength = 14 };
enum { BitmapRootRetryMicroseconds = 1000000 };

_Static_assert(offsetof(ShellUpdateHookStats, originalTarget) == 16, "ShellUI update shim target offset changed");
_Static_assert(sizeof(ShellUpdateProtectionTrace) == 88, "ShellUI protection trace ABI changed");
_Static_assert(sizeof(ShellUpdateMaxProtectionTrace) == 64, "ShellUI max-protection trace ABI changed");
_Static_assert(sizeof(ShellUpdateShortProtectionTrace) == 64, "ShellUI short protection trace ABI changed");

__attribute__((visibility("default"))) ShellUpdateHookStats g_shellUpdateHookStats = {.magic = UINT64_C(0x57494e5348554931), .state = HookInert, .lastBitmapResult = -9999, .lastReceiverResult = -9999, .receiverStartResult = -9999};
__attribute__((visibility("default"))) ShellUpdateProtectionTrace g_shellUpdateProtectionTrace = {.magic = UINT64_C(0x575350524f543031), .beforeQueryStatus = -9999, .mprotectStatus = -9999, .afterQueryStatus = -9999, .restoreStatus = -9999, .result = -9999};
__attribute__((visibility("default"))) ShellUpdateMaxProtectionTrace g_shellUpdateMaxProtectionTrace = {.magic = UINT64_C(0x57534d50524f5431), .beforeProtection = -9999, .raiseStatus = -9999, .raisedQueryStatus = -9999, .raisedProtection = -9999, .restoreStatus = -9999, .restoredQueryStatus = -9999, .restoredProtection = -9999, .result = -9999};
__attribute__((visibility("default"))) ShellUpdateShortProtectionTrace g_shellUpdateShortProtectionTrace = {.magic = UINT64_C(0x57535053484f5254), .mprotectStatus = -9999, .afterQueryStatus = -9999, .restoreStatus = -9999, .result = -9999};
#if !WINSHIPPING_SHELL_MENU_MODE && !WINSHIPPING_SHELL_TEXTURE_DIAG
static uint64_t nextBitmapAttemptAfter;
#endif

static int trace_protection_result(int result) {
    g_shellUpdateProtectionTrace.result = result;
    if (g_shellUpdateShortProtectionTrace.address) g_shellUpdateShortProtectionTrace.result = result;
    return result;
}

static void update_timing(uint64_t *last, uint64_t *maximum, uint64_t start, uint64_t end) {
    const uint64_t elapsed = end >= start ? end - start : 0;
    __atomic_store_n(last, elapsed, __ATOMIC_RELAXED);
    uint64_t previous = __atomic_load_n(maximum, __ATOMIC_RELAXED);
    while (elapsed > previous && !__atomic_compare_exchange_n(maximum, &previous, elapsed, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

static int mapped_span(uintptr_t address, size_t length, int requiredProtection, int *actualProtection) {
    void *begin = NULL;
    void *end = NULL;
    int protection = 0;
    if (address < 0x10000u || address > UINTPTR_MAX - length || sceKernelQueryMemoryProtection((void *)address, &begin, &end, &protection) != 0) return 0;
    if ((uintptr_t)begin > address || (uintptr_t)end < address + length || (protection & requiredProtection) != requiredProtection) return 0;
    if (actualProtection) *actualProtection = protection;
    return 1;
}

static int original_protection_restored(uintptr_t entry, int originalProtection) {
    int actualProtection = 0;
    return mapped_span(entry, UpdatePrefixLength, originalProtection, &actualProtection) && actualProtection == originalProtection;
}

static int read_entry(uintptr_t entry, uint8_t output[UpdatePrefixLength]) {
    uint8_t first[UpdatePrefixLength];
    volatile const uint8_t *source = (volatile const uint8_t *)entry;
    for (size_t index = 0; index < UpdatePrefixLength; ++index) first[index] = source[index];
    for (size_t index = 0; index < UpdatePrefixLength; ++index) output[index] = source[index];
    return memcmp(first, output, UpdatePrefixLength) == 0;
}


static int goldhen_target_matches(uintptr_t target) {
    static const uint8_t expectedFirst[] = {0xf3, 0x0f, 0x1e, 0xfa, 0x51, 0x48, 0x8b, 0x05};
    static const uint8_t expectedCall[] = {0xff, 0x50, 0x08};
    if (!mapped_span(target, 15, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC, NULL)) return 0;
    uint8_t first[15];
    uint8_t second[15];
    volatile const uint8_t *source = (volatile const uint8_t *)target;
    for (size_t index = 0; index < sizeof(first); ++index) first[index] = source[index];
    for (size_t index = 0; index < sizeof(second); ++index) second[index] = source[index];
    return memcmp(first, second, sizeof(first)) == 0 && memcmp(first, expectedFirst, sizeof(expectedFirst)) == 0 && memcmp(first + 12, expectedCall, sizeof(expectedCall)) == 0;
}

static __attribute__((unused)) int swap_checked(uintptr_t entry, uintptr_t oldTarget, uintptr_t newTarget) {
    const uintptr_t page = entry & ~(uintptr_t)(PageSize - 1);
    g_shellUpdateProtectionTrace = (ShellUpdateProtectionTrace){.magic = UINT64_C(0x575350524f543031), .entry = entry, .page = page, .beforeQueryStatus = -9999, .mprotectStatus = -9999, .afterQueryStatus = -9999, .restoreStatus = -9999, .result = -9999};
    g_shellUpdateShortProtectionTrace = (ShellUpdateShortProtectionTrace){.magic = UINT64_C(0x57535053484f5254), .mprotectStatus = -9999, .afterQueryStatus = -9999, .restoreStatus = -9999, .result = -9999};
    uintptr_t protectedAddress = page;
    size_t protectedLength = PageSize;
    int32_t *restoreStatus = &g_shellUpdateProtectionTrace.restoreStatus;
    int originalProtection = 0;
    if (!mapped_span(entry, UpdatePrefixLength, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC, &originalProtection)) return trace_protection_result(-1);
    if (originalProtection != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC) || !mapped_span(page, PageSize, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC, NULL)) return trace_protection_result(-2);
    uint8_t before[UpdatePrefixLength];
    if (!read_entry(entry, before) || !shell_update_chain_validate(before, entry, oldTarget)) return trace_protection_result(-3);
    void *beforeBegin = NULL;
    void *beforeEnd = NULL;
    int beforeProtection = 0;
    g_shellUpdateProtectionTrace.beforeQueryStatus = sceKernelQueryMemoryProtection((void *)entry, &beforeBegin, &beforeEnd, &beforeProtection);
    g_shellUpdateProtectionTrace.beforeBegin = (uintptr_t)beforeBegin;
    g_shellUpdateProtectionTrace.beforeEnd = (uintptr_t)beforeEnd;
    g_shellUpdateProtectionTrace.beforeProtection = beforeProtection;
    g_shellUpdateProtectionTrace.mprotectStatus = sceKernelMprotect((const void *)page, PageSize, originalProtection | ORBIS_KERNEL_PROT_CPU_WRITE);
    if (g_shellUpdateProtectionTrace.mprotectStatus != 0) return trace_protection_result(-4);
    void *afterBegin = NULL;
    void *afterEnd = NULL;
    int afterProtection = 0;
    g_shellUpdateProtectionTrace.afterQueryStatus = sceKernelQueryMemoryProtection((void *)entry, &afterBegin, &afterEnd, &afterProtection);
    g_shellUpdateProtectionTrace.afterBegin = (uintptr_t)afterBegin;
    g_shellUpdateProtectionTrace.afterEnd = (uintptr_t)afterEnd;
    g_shellUpdateProtectionTrace.afterProtection = afterProtection;
    if (g_shellUpdateProtectionTrace.afterQueryStatus != 0 || (uintptr_t)afterBegin > entry || (uintptr_t)afterEnd < entry + UpdatePrefixLength || (afterProtection & (ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) != (ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) {
        g_shellUpdateProtectionTrace.restoreStatus = sceKernelMprotect((const void *)page, PageSize, originalProtection);
        if (g_shellUpdateProtectionTrace.restoreStatus != 0) return trace_protection_result(-10);
        if (!original_protection_restored(entry, originalProtection)) return trace_protection_result(-13);
#if WINSHIPPING_SHELL_SHORT_PROTECT_EXPERIMENT
        if (g_shellUpdateProtectionTrace.beforeQueryStatus != 0 || beforeProtection != originalProtection || (uintptr_t)beforeBegin > entry || (uintptr_t)beforeEnd < entry + UpdatePrefixLength || g_shellUpdateProtectionTrace.afterQueryStatus != 0 || afterProtection != originalProtection || (uintptr_t)afterBegin > entry || (uintptr_t)afterEnd < entry + UpdatePrefixLength || !read_entry(entry, before) || !shell_update_chain_validate(before, entry, oldTarget)) return trace_protection_result(-5);
        g_shellUpdateShortProtectionTrace.address = entry;
        g_shellUpdateShortProtectionTrace.length = GoldhenJumpLength;
        g_shellUpdateShortProtectionTrace.mprotectStatus = sceKernelMprotect((const void *)entry, GoldhenJumpLength, originalProtection | ORBIS_KERNEL_PROT_CPU_WRITE);
        if (g_shellUpdateShortProtectionTrace.mprotectStatus != 0) {
            g_shellUpdateShortProtectionTrace.restoreStatus = sceKernelMprotect((const void *)entry, GoldhenJumpLength, originalProtection);
            if (g_shellUpdateShortProtectionTrace.restoreStatus != 0 || !original_protection_restored(entry, originalProtection)) return trace_protection_result(-13);
            return trace_protection_result(-14);
        }
        void *shortBegin = NULL;
        void *shortEnd = NULL;
        int shortProtection = 0;
        g_shellUpdateShortProtectionTrace.afterQueryStatus = sceKernelQueryMemoryProtection((void *)entry, &shortBegin, &shortEnd, &shortProtection);
        g_shellUpdateShortProtectionTrace.afterBegin = (uintptr_t)shortBegin;
        g_shellUpdateShortProtectionTrace.afterEnd = (uintptr_t)shortEnd;
        g_shellUpdateShortProtectionTrace.afterProtection = shortProtection;
        if (g_shellUpdateShortProtectionTrace.afterQueryStatus != 0 || (uintptr_t)shortBegin > entry || (uintptr_t)shortEnd < entry + UpdatePrefixLength || (shortProtection & (ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) != (ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) {
            g_shellUpdateShortProtectionTrace.restoreStatus = sceKernelMprotect((const void *)entry, GoldhenJumpLength, originalProtection);
            if (g_shellUpdateShortProtectionTrace.restoreStatus != 0 || !original_protection_restored(entry, originalProtection)) return trace_protection_result(-13);
            return trace_protection_result(-15);
        }
        protectedAddress = entry;
        protectedLength = GoldhenJumpLength;
        restoreStatus = &g_shellUpdateShortProtectionTrace.restoreStatus;
#else
        return trace_protection_result(-5);
#endif
    }
    uint8_t second[UpdatePrefixLength];
    uintptr_t observed = 0;
    if (!read_entry(entry, second) || !shell_update_chain_validate(second, entry, oldTarget)) {
        *restoreStatus = sceKernelMprotect((const void *)protectedAddress, protectedLength, originalProtection);
        if (*restoreStatus != 0) return trace_protection_result(-10);
        if (!original_protection_restored(entry, originalProtection)) return trace_protection_result(-13);
        return trace_protection_result(-6);
    }
    if (!shell_update_chain_swap(entry, oldTarget, newTarget, &observed)) {
        *restoreStatus = sceKernelMprotect((const void *)protectedAddress, protectedLength, originalProtection);
        if (*restoreStatus != 0) return trace_protection_result(-10);
        if (!original_protection_restored(entry, originalProtection)) return trace_protection_result(-13);
        return trace_protection_result(-7);
    }
    __atomic_store_n(&g_shellUpdateHookStats.everHooked, 1, __ATOMIC_RELEASE);
    *restoreStatus = sceKernelMprotect((const void *)protectedAddress, protectedLength, originalProtection);
    if (*restoreStatus != 0) {
        uintptr_t reverted = 0;
        if (!shell_update_chain_swap(entry, newTarget, oldTarget, &reverted)) return trace_protection_result(-11);
        *restoreStatus = sceKernelMprotect((const void *)protectedAddress, protectedLength, originalProtection);
        if (*restoreStatus != 0) return trace_protection_result(-12);
        return trace_protection_result(-8);
    }
    uint8_t after[UpdatePrefixLength];
    if (!original_protection_restored(entry, originalProtection) || !read_entry(entry, after) || !shell_update_chain_validate(after, entry, newTarget)) return trace_protection_result(-9);
    return trace_protection_result(0);
}

#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT
static int max_trace_result(int result) {
    g_shellUpdateMaxProtectionTrace.result = result;
    return result;
}

static int query_full_page_protection(uintptr_t entry, uintptr_t page, int expected, int32_t *queryStatus, int32_t *actualProtection) {
    void *begin = NULL;
    void *end = NULL;
    int protection = 0;
    const int status = sceKernelQueryMemoryProtection((void *)entry, &begin, &end, &protection);
    *queryStatus = status;
    *actualProtection = protection;
    return status == 0 && (uintptr_t)begin <= page && (uintptr_t)end >= page + PageSize && protection == expected;
}

static int restore_max_protection(uintptr_t entry, uintptr_t page) {
    g_shellUpdateMaxProtectionTrace.restoreStatus = shell_ps4debug_max_protect(page, PageSize, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC);
    const int restored = query_full_page_protection(entry, page, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC, &g_shellUpdateMaxProtectionTrace.restoredQueryStatus, &g_shellUpdateMaxProtectionTrace.restoredProtection);
    if (g_shellUpdateMaxProtectionTrace.restoreStatus == 0 && restored) return 0;
    __atomic_store_n(&g_shellUpdateHookStats.everHooked, 1, __ATOMIC_RELEASE);
    return -1;
}

static int swap_checked_ps4debug(uintptr_t entry, uintptr_t oldTarget, uintptr_t newTarget) {
    const uintptr_t page = entry & ~(uintptr_t)(PageSize - 1);
    g_shellUpdateMaxProtectionTrace = (ShellUpdateMaxProtectionTrace){.magic = UINT64_C(0x57534d50524f5431), .entry = entry, .page = page, .beforeProtection = -9999, .raiseStatus = -9999, .raisedQueryStatus = -9999, .raisedProtection = -9999, .restoreStatus = -9999, .restoredQueryStatus = -9999, .restoredProtection = -9999, .result = -9999};
    int originalProtection = 0;
    if (!mapped_span(entry, UpdatePrefixLength, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC, &originalProtection) || originalProtection != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return max_trace_result(-40);
    if (!mapped_span(page, PageSize, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC, NULL)) return max_trace_result(-41);
    int32_t beforeStatus = -9999;
    if (!query_full_page_protection(entry, page, originalProtection, &beforeStatus, &g_shellUpdateMaxProtectionTrace.beforeProtection)) return max_trace_result(-42);
    uint8_t before[UpdatePrefixLength];
    if (!read_entry(entry, before) || !shell_update_chain_validate(before, entry, oldTarget)) return max_trace_result(-43);
    g_shellUpdateMaxProtectionTrace.raiseStatus = shell_ps4debug_max_protect(page, PageSize, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC);
    if (g_shellUpdateMaxProtectionTrace.raiseStatus != 0) {
        if (restore_max_protection(entry, page) != 0) return max_trace_result(-44);
        return max_trace_result(-45);
    }
    if (!query_full_page_protection(entry, page, ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE | ORBIS_KERNEL_PROT_CPU_EXEC, &g_shellUpdateMaxProtectionTrace.raisedQueryStatus, &g_shellUpdateMaxProtectionTrace.raisedProtection)) {
        if (restore_max_protection(entry, page) != 0) return max_trace_result(-46);
        return max_trace_result(-47);
    }
    uint8_t second[UpdatePrefixLength];
    if (!read_entry(entry, second) || !shell_update_chain_validate(second, entry, oldTarget)) {
        if (restore_max_protection(entry, page) != 0) return max_trace_result(-48);
        return max_trace_result(-49);
    }
    uintptr_t observed = 0;
    if (!shell_update_chain_swap(entry, oldTarget, newTarget, &observed)) {
        g_shellUpdateMaxProtectionTrace.observedTarget = observed;
        if (restore_max_protection(entry, page) != 0) return max_trace_result(-50);
        return max_trace_result(-51);
    }
    g_shellUpdateMaxProtectionTrace.observedTarget = observed;
    __atomic_store_n(&g_shellUpdateHookStats.everHooked, 1, __ATOMIC_RELEASE);
    if (restore_max_protection(entry, page) != 0) return max_trace_result(-52);
    uint8_t after[UpdatePrefixLength];
    if (!read_entry(entry, after) || !shell_update_chain_validate(after, entry, newTarget)) return max_trace_result(-53);
    return max_trace_result(0);
}
#endif

static __attribute__((used, noinline)) void shell_update_after_original(void) {
    __atomic_add_fetch(&g_shellUpdateHookStats.activeCallbacks, 1, __ATOMIC_ACQ_REL);
    __atomic_add_fetch(&g_shellUpdateHookStats.callbackCount, 1, __ATOMIC_RELAXED);
    const uint64_t ourStart = sceKernelGetProcessTime();
    if (__atomic_load_n(&g_shellUpdateHookStats.state, __ATOMIC_ACQUIRE) == HookInstalled) {
        MonoThread *current = mono_thread_current();
        MonoThread *monoMainThread = mono_thread_get_main();
        if (current && monoMainThread && current == monoMainThread) {
            __atomic_add_fetch(&g_shellUpdateHookStats.mainThreadCallbacks, 1, __ATOMIC_RELAXED);
            __atomic_store_n(&g_shellUpdateHookStats.mainThreadProof, 1, __ATOMIC_RELEASE);
            __atomic_store_n(&g_shellUpdateHookStats.uiThreadId, (uint64_t)(uintptr_t)scePthreadSelf(), __ATOMIC_RELEASE);
            __atomic_add_fetch(&g_shellUpdateHookStats.uiCallbackDepth, 1, __ATOMIC_ACQ_REL);
            if (__atomic_load_n(&g_shellUpdateHookStats.hideRequested, __ATOMIC_ACQUIRE)) {
#if WINSHIPPING_SHELL_TEXTURE_DIAG
                const int result = shell_texture_diag_hide_on_ui_thread();
#else
                const int result = shell_probe_hide_bitmap_on_ui_thread();
#endif
                __atomic_store_n(&g_shellUpdateHookStats.lastBitmapResult, result, __ATOMIC_RELEASE);
                if (result == 0) __atomic_store_n(&g_shellUpdateHookStats.hideRequested, 0, __ATOMIC_RELEASE);
            }
#if WINSHIPPING_SHELL_TEXTURE_DIAG
            else {
                const int result = shell_texture_diag_update_on_ui_thread(ourStart);
                if (result != 0) __atomic_store_n(&g_shellUpdateHookStats.lastBitmapResult, result, __ATOMIC_RELEASE);
                if (__atomic_load_n(&g_shellTextureDiagStats.updates, __ATOMIC_ACQUIRE)) __atomic_store_n(&g_shellUpdateHookStats.firstImageAttempted, 1, __ATOMIC_RELEASE);
            }
#elif WINSHIPPING_SHELL_MENU_MODE
            else {
                const int result = shell_menu_bridge_update_on_ui_thread();
                if (result != 0 && result != -1 && result != SHELL_BITMAP_ROOT_UNAVAILABLE) __atomic_store_n(&g_shellUpdateHookStats.lastBitmapResult, result, __ATOMIC_RELEASE);
                if (result == 0 && shell_bitmap_is_active()) {
                    __atomic_store_n(&g_shellUpdateHookStats.firstImageAttempted, 1, __ATOMIC_RELEASE);
                    __atomic_store_n(&g_shellUpdateHookStats.lastBitmapResult, 0, __ATOMIC_RELEASE);
                }
            }
#else
            else if (!__atomic_load_n(&g_shellUpdateHookStats.firstImageAttempted, __ATOMIC_ACQUIRE) && ourStart >= __atomic_load_n(&nextBitmapAttemptAfter, __ATOMIC_ACQUIRE)) {
                uint32_t expected = 0;
                if (__atomic_compare_exchange_n(&g_shellUpdateHookStats.firstImageAttempted, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                    const int result = shell_probe_show_bitmap_on_ui_thread();
                    __atomic_store_n(&g_shellUpdateHookStats.lastBitmapResult, result, __ATOMIC_RELEASE);
                    shell_log_number("winshipping ShellUI update: bitmap result=", result);
                    if (result == SHELL_BITMAP_ROOT_UNAVAILABLE) {
                        const uint64_t deadline = ourStart <= UINT64_MAX - BitmapRootRetryMicroseconds ? ourStart + BitmapRootRetryMicroseconds : UINT64_MAX;
                        __atomic_store_n(&nextBitmapAttemptAfter, deadline, __ATOMIC_RELEASE);
                        __atomic_store_n(&g_shellUpdateHookStats.firstImageAttempted, 0, __ATOMIC_RELEASE);
                    }
                }
            }
#endif
#if !WINSHIPPING_SHELL_MENU_MODE && !WINSHIPPING_SHELL_TEXTURE_DIAG
            if (shell_receiver_is_active()) {
                const int result = shell_receiver_update_on_ui_thread();
                __atomic_add_fetch(&g_shellUpdateHookStats.receiverCallbacks, 1, __ATOMIC_RELAXED);
                __atomic_store_n(&g_shellUpdateHookStats.lastReceiverResult, result, __ATOMIC_RELEASE);
            }
#endif
            __atomic_sub_fetch(&g_shellUpdateHookStats.uiCallbackDepth, 1, __ATOMIC_ACQ_REL);
        }
    }
    update_timing(&g_shellUpdateHookStats.lastWinshippingMicroseconds, &g_shellUpdateHookStats.maxWinshippingMicroseconds, ourStart, sceKernelGetProcessTime());
    __atomic_sub_fetch(&g_shellUpdateHookStats.activeCallbacks, 1, __ATOMIC_ACQ_REL);
}

/* Match GoldHEN's entry ABI: call its saved target before C touches Mono or the argument registers. */
__attribute__((visibility("default"), naked, used)) void shell_update_callback(void) {
    __asm__ volatile("endbr64\n\tpush %rcx\n\tmov g_shellUpdateHookStats@GOTPCREL(%rip), %rax\n\tmov 16(%rax), %rax\n\tcall *%rax\n\tpop %rcx\n\tjmp shell_update_after_original");
}

int shell_update_hook_is_active(void) { return __atomic_load_n(&g_shellUpdateHookStats.everHooked, __ATOMIC_ACQUIRE) != 0; }
int shell_update_hook_is_quiescent(void) {
    const int state = __atomic_load_n(&g_shellUpdateHookStats.state, __ATOMIC_ACQUIRE);
    return (state == HookInert || state == HookRestored) && __atomic_load_n(&g_shellUpdateHookStats.activeCallbacks, __ATOMIC_ACQUIRE) == 0;
}
int shell_update_hook_has_ui_thread_proof(void) { return __atomic_load_n(&g_shellUpdateHookStats.state, __ATOMIC_ACQUIRE) == HookInstalled && __atomic_load_n(&g_shellUpdateHookStats.mainThreadProof, __ATOMIC_ACQUIRE) != 0; }
int shell_update_hook_is_ui_thread(void) { return __atomic_load_n(&g_shellUpdateHookStats.state, __ATOMIC_ACQUIRE) == HookInstalled && __atomic_load_n(&g_shellUpdateHookStats.uiCallbackDepth, __ATOMIC_ACQUIRE) != 0 && __atomic_load_n(&g_shellUpdateHookStats.uiThreadId, __ATOMIC_ACQUIRE) == (uint64_t)(uintptr_t)scePthreadSelf(); }

int shell_probe_install_update_chain(uintptr_t expectedEntry, uintptr_t expectedGoldhenTarget) {
    if (!shell_target_is_shellui()) return -1;
    uintptr_t resolvedMethodEntry = 0;
    if (shell_probe_resolve_update_entry(&resolvedMethodEntry) != 0 || resolvedMethodEntry != expectedEntry) return -4;
    int expected = HookInert;
    if (!__atomic_compare_exchange_n(&g_shellUpdateHookStats.state, &expected, HookChanging, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return -2;
    const uintptr_t callback = (uintptr_t)&shell_update_callback;
    if (!mapped_span(callback, 1, ORBIS_KERNEL_PROT_CPU_EXEC, NULL) || !goldhen_target_matches(expectedGoldhenTarget)) {
        __atomic_store_n(&g_shellUpdateHookStats.state, HookInert, __ATOMIC_RELEASE);
        return -3;
    }
    __atomic_store_n(&g_shellUpdateHookStats.entry, expectedEntry, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellUpdateHookStats.originalTarget, expectedGoldhenTarget, __ATOMIC_RELEASE);
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT
    const int result = swap_checked_ps4debug(expectedEntry, expectedGoldhenTarget, callback);
#else
    const int result = swap_checked(expectedEntry, expectedGoldhenTarget, callback);
#endif
    __atomic_store_n(&g_shellUpdateHookStats.state, result == 0 ? HookInstalled : __atomic_load_n(&g_shellUpdateHookStats.everHooked, __ATOMIC_ACQUIRE) ? HookFault : HookInert, __ATOMIC_RELEASE);
    return result;
}

int shell_probe_auto_install_update_chain(void) {
    uintptr_t entry = 0;
    const int resolved = shell_probe_resolve_update_entry(&entry);
    if (resolved != 0) return resolved;
    uint8_t bytes[UpdatePrefixLength];
    if (!read_entry(entry, bytes)) return -20;
    uintptr_t target = 0;
    if (!shell_update_chain_decode_target(bytes, entry, &target)) return -21;
    if (!goldhen_target_matches(target)) return -24;
    return shell_probe_install_update_chain(entry, target);
}

int shell_probe_request_bitmap_hide(void) {
    if (__atomic_load_n(&g_shellUpdateHookStats.state, __ATOMIC_ACQUIRE) != HookInstalled) return -1;
#if WINSHIPPING_SHELL_MENU_MODE
    shell_menu_bridge_stop();
#endif
    __atomic_store_n(&g_shellUpdateHookStats.hideRequested, 1, __ATOMIC_RELEASE);
    return 0;
}

int shell_probe_remove_update_chain(void) {
    if (!shell_target_is_shellui()) return -1;
#if WINSHIPPING_SHELL_MENU_MODE
    shell_menu_bridge_stop();
#endif
#if !WINSHIPPING_SHELL_MENU_MODE && !WINSHIPPING_SHELL_TEXTURE_DIAG
    if (shell_receiver_is_active()) return -2;
#endif
    if (shell_bitmap_is_active() || __atomic_load_n(&g_shellUpdateHookStats.hideRequested, __ATOMIC_ACQUIRE)) return -2;
#if WINSHIPPING_SHELL_TEXTURE_DIAG
    if (shell_texture_diag_is_active()) return -2;
#endif
    int expected = HookInstalled;
    if (!__atomic_compare_exchange_n(&g_shellUpdateHookStats.state, &expected, HookChanging, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return -3;
    const uintptr_t entry = __atomic_load_n(&g_shellUpdateHookStats.entry, __ATOMIC_ACQUIRE);
    const uintptr_t original = __atomic_load_n(&g_shellUpdateHookStats.originalTarget, __ATOMIC_ACQUIRE);
#if WINSHIPPING_SHELL_PS4DEBUG_PROTECT
    const int result = swap_checked_ps4debug(entry, (uintptr_t)&shell_update_callback, original);
#else
    const int result = swap_checked(entry, (uintptr_t)&shell_update_callback, original);
#endif
    if (result != 0) {
        __atomic_store_n(&g_shellUpdateHookStats.state, HookFault, __ATOMIC_RELEASE);
        return result;
    }
    for (int attempt = 0; attempt < 100 && __atomic_load_n(&g_shellUpdateHookStats.activeCallbacks, __ATOMIC_ACQUIRE) != 0; ++attempt) sceKernelUsleep(1000);
    __atomic_store_n(&g_shellUpdateHookStats.state, HookRestored, __ATOMIC_RELEASE);
#if WINSHIPPING_SHELL_MENU_MODE
    shell_menu_bridge_release();
#endif
    return __atomic_load_n(&g_shellUpdateHookStats.activeCallbacks, __ATOMIC_ACQUIRE) == 0 ? 0 : -4;
}
