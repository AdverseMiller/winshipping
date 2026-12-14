#ifndef WINSHIPPING_PS4_MAC_ENTRY_PATCH_PLAN_H
#define WINSHIPPING_PS4_MAC_ENTRY_PATCH_PLAN_H

#include <stddef.h>
#include <stdint.h>

#define WINSHIPPING_MAC_ENTRY_SIZE 8u
#define WINSHIPPING_MAC_TRAMPOLINE_SIZE 22u

typedef struct WinshippingMacEntryPatchPlan {
    uint8_t original[WINSHIPPING_MAC_ENTRY_SIZE];
    uint8_t patch[WINSHIPPING_MAC_ENTRY_SIZE];
    uint8_t trampoline[WINSHIPPING_MAC_TRAMPOLINE_SIZE];
} WinshippingMacEntryPatchPlan;

int winshipping_mac_entry_patch_plan(uintptr_t target, uintptr_t replacement, const uint8_t *prologue, size_t prologueLength, WinshippingMacEntryPatchPlan *plan);

#endif
