#ifndef WINSHIPPING_PS4_MAC_ENTRY_DETOUR_H
#define WINSHIPPING_PS4_MAC_ENTRY_DETOUR_H

#include "EntryPatchPlan.h"

#include <stdint.h>

typedef struct WinshippingMacEntryDetour {
    uintptr_t target;
    uintptr_t replacement;
    void *trampoline;
    WinshippingMacEntryPatchPlan plan;
    uint8_t installed;
    int32_t observedProtection;
} WinshippingMacEntryDetour;

int winshipping_mac_entry_detour_prepare(WinshippingMacEntryDetour *detour, uintptr_t target, uintptr_t replacement);
int winshipping_mac_entry_detour_install(WinshippingMacEntryDetour *detour);

#endif
