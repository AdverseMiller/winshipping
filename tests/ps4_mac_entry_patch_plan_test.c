#include "platform/ps4/mac/EntryPatchPlan.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

static const uint8_t g_prologue[WINSHIPPING_MAC_ENTRY_SIZE] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56};

static int32_t jump_displacement(const WinshippingMacEntryPatchPlan *plan) {
    int32_t value;
    memcpy(&value, plan->patch + 1u, sizeof(value));
    return value;
}

int main(void) {
    const uintptr_t target = UINT64_C(0x80028b800);
    WinshippingMacEntryPatchPlan plan;
    assert(winshipping_mac_entry_patch_plan(target, target + 0x600000u, g_prologue, sizeof(g_prologue), &plan) == 0);
    assert(memcmp(plan.original, g_prologue, sizeof(g_prologue)) == 0);
    assert(plan.patch[0] == 0xe9 && plan.patch[5] == 0x90 && plan.patch[6] == 0x90 && plan.patch[7] == 0x90);
    assert(target + 5u + jump_displacement(&plan) == target + 0x600000u);
    assert(memcmp(plan.trampoline, g_prologue, sizeof(g_prologue)) == 0);
    assert(plan.trampoline[8] == 0xff && plan.trampoline[9] == 0x25);
    for (size_t index = 10u; index < 14u; ++index) assert(plan.trampoline[index] == 0u);
    uint64_t resume;
    memcpy(&resume, plan.trampoline + 14u, sizeof(resume));
    assert(resume == target + WINSHIPPING_MAC_ENTRY_SIZE);

    assert(winshipping_mac_entry_patch_plan(target, target - 0x1000u, g_prologue, sizeof(g_prologue), &plan) == 0);
    assert(jump_displacement(&plan) == -0x1005);
    assert(winshipping_mac_entry_patch_plan(target, target + 5u + (uintptr_t)INT32_MAX, g_prologue, sizeof(g_prologue), &plan) == 0);
    assert(jump_displacement(&plan) == INT32_MAX);
    assert(winshipping_mac_entry_patch_plan(target, target + 6u + (uintptr_t)INT32_MAX, g_prologue, sizeof(g_prologue), &plan) == -3);
    assert(winshipping_mac_entry_patch_plan(target, target + 5u - ((uintptr_t)INT32_MAX + 1u), g_prologue, sizeof(g_prologue), &plan) == 0);
    assert(jump_displacement(&plan) == INT32_MIN);
    assert(winshipping_mac_entry_patch_plan(target, target + 4u - ((uintptr_t)INT32_MAX + 1u), g_prologue, sizeof(g_prologue), &plan) == -3);

    uint8_t changed[WINSHIPPING_MAC_ENTRY_SIZE];
    memcpy(changed, g_prologue, sizeof(changed));
    changed[6] ^= 1u;
    assert(winshipping_mac_entry_patch_plan(target, target + 0x1000u, changed, sizeof(changed), &plan) == -2);
    assert(winshipping_mac_entry_patch_plan(target + 1u, target + 0x1000u, g_prologue, sizeof(g_prologue), &plan) == -1);
    assert(winshipping_mac_entry_patch_plan(target, target + 0x1000u, g_prologue, sizeof(g_prologue) - 1u, &plan) == -1);
    return 0;
}
