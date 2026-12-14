#include "EntryPatchPlan.h"

#include <limits.h>
#include <string.h>

static const uint8_t g_expectedPrologue[WINSHIPPING_MAC_ENTRY_SIZE] = {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56};

int winshipping_mac_entry_patch_plan(uintptr_t target, uintptr_t replacement, const uint8_t *prologue, size_t prologueLength, WinshippingMacEntryPatchPlan *plan) {
    if (!target || !replacement || !prologue || !plan || prologueLength < WINSHIPPING_MAC_ENTRY_SIZE || (target & 7u)) return -1;
    if (target > UINTPTR_MAX - WINSHIPPING_MAC_ENTRY_SIZE || target > UINTPTR_MAX - 5u) return -1;
    if (memcmp(prologue, g_expectedPrologue, WINSHIPPING_MAC_ENTRY_SIZE) != 0) return -2;
    const uintptr_t next = target + 5u;
    int32_t displacement;
    if (replacement >= next) {
        const uintptr_t distance = replacement - next;
        if (distance > INT32_MAX) return -3;
        displacement = (int32_t)distance;
    } else {
        const uintptr_t distance = next - replacement;
        if (distance > (uintptr_t)INT32_MAX + 1u) return -3;
        displacement = distance == (uintptr_t)INT32_MAX + 1u ? INT32_MIN : -(int32_t)distance;
    }
    memset(plan, 0, sizeof(*plan));
    memcpy(plan->original, prologue, WINSHIPPING_MAC_ENTRY_SIZE);
    plan->patch[0] = 0xe9;
    memcpy(plan->patch + 1u, &displacement, sizeof(displacement));
    memset(plan->patch + 5u, 0x90, 3u);
    memcpy(plan->trampoline, prologue, WINSHIPPING_MAC_ENTRY_SIZE);
    plan->trampoline[8] = 0xff;
    plan->trampoline[9] = 0x25;
    const uintptr_t resume = target + WINSHIPPING_MAC_ENTRY_SIZE;
    const uint64_t resumeAddress = (uint64_t)resume;
    memcpy(plan->trampoline + 14u, &resumeAddress, sizeof(resumeAddress));
    return 0;
}
