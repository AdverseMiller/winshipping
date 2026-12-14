#ifndef WINSHIPPING_PS4_SHELL_UPDATE_HOOK_H
#define WINSHIPPING_PS4_SHELL_UPDATE_HOOK_H

#include <stdint.h>

typedef struct ShellUpdateHookStats {
    uint64_t magic;
    uint64_t entry;
    uint64_t originalTarget;
    uint64_t callbackCount;
    uint64_t mainThreadCallbacks;
    uint64_t receiverCallbacks;
    uint64_t lastWinshippingMicroseconds;
    uint64_t maxWinshippingMicroseconds;
    uint64_t uiThreadId;
    int32_t state;
    int32_t lastBitmapResult;
    int32_t lastReceiverResult;
    int32_t receiverStartResult;
    int32_t activeCallbacks;
    uint32_t firstImageAttempted;
    uint32_t mainThreadProof;
    uint32_t hideRequested;
    uint32_t everHooked;
    uint32_t uiCallbackDepth;
} ShellUpdateHookStats;

typedef struct ShellUpdateProtectionTrace {
    uint64_t magic;
    uint64_t entry;
    uint64_t page;
    uint64_t beforeBegin;
    uint64_t beforeEnd;
    uint64_t afterBegin;
    uint64_t afterEnd;
    int32_t beforeQueryStatus;
    int32_t beforeProtection;
    int32_t mprotectStatus;
    int32_t afterQueryStatus;
    int32_t afterProtection;
    int32_t restoreStatus;
    int32_t result;
    int32_t reserved;
} ShellUpdateProtectionTrace;

typedef struct ShellUpdateMaxProtectionTrace {
    uint64_t magic;
    uint64_t entry;
    uint64_t page;
    uint64_t observedTarget;
    int32_t beforeProtection;
    int32_t raiseStatus;
    int32_t raisedQueryStatus;
    int32_t raisedProtection;
    int32_t restoreStatus;
    int32_t restoredQueryStatus;
    int32_t restoredProtection;
    int32_t result;
} ShellUpdateMaxProtectionTrace;

typedef struct ShellUpdateShortProtectionTrace {
    uint64_t magic;
    uint64_t address;
    uint64_t length;
    uint64_t afterBegin;
    uint64_t afterEnd;
    int32_t mprotectStatus;
    int32_t afterQueryStatus;
    int32_t afterProtection;
    int32_t restoreStatus;
    int32_t result;
    int32_t reserved;
} ShellUpdateShortProtectionTrace;

/* Read-only ps4debug can sample these aligned counters; state 2 means installed. */
extern ShellUpdateHookStats g_shellUpdateHookStats;
extern ShellUpdateProtectionTrace g_shellUpdateProtectionTrace;
extern ShellUpdateMaxProtectionTrace g_shellUpdateMaxProtectionTrace;
extern ShellUpdateShortProtectionTrace g_shellUpdateShortProtectionTrace;

int shell_update_hook_is_active(void);
int shell_update_hook_is_quiescent(void);
int shell_update_hook_has_ui_thread_proof(void);
int shell_update_hook_is_ui_thread(void);

/* The entry must resolve to the current ShellUI Application.Update method; the target must pass runtime validation. */
int shell_probe_install_update_chain(uintptr_t expectedEntry, uintptr_t expectedGoldhenTarget);
int shell_probe_remove_update_chain(void);
int shell_probe_request_bitmap_hide(void);

/* Called only by an opt-in post-load worker. */
__attribute__((visibility("hidden"))) int shell_probe_resolve_update_entry(uintptr_t *entry);
__attribute__((visibility("hidden"))) int shell_probe_auto_install_update_chain(void);

/* Manual diagnostic. Mono may compile the method; this does not install a hook or create a widget. */
int shell_probe_inspect_update_entry(void);

#endif
