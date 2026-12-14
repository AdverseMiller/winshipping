#include "ShellUpdateChain.h"

#include <string.h>

int shell_update_chain_target_is_atomic(uintptr_t entry) {
    if (entry > UINTPTR_MAX - SHELL_UPDATE_CHAIN_BYTES) return 0;
    const uintptr_t slot = entry + SHELL_UPDATE_CHAIN_TARGET_OFFSET;
    return (slot & 63u) <= 56u && (slot & 0x3fffu) <= 0x3ff8u;
}

int shell_update_chain_decode_target(const uint8_t bytes[SHELL_UPDATE_CHAIN_BYTES], uintptr_t entry, uintptr_t *target) {
    static const uint8_t jump[] = {0xff, 0x25, 0, 0, 0, 0};
    uintptr_t found = 0;
    if (!bytes || !target || !shell_update_chain_target_is_atomic(entry)) return 0;
    if (memcmp(bytes, jump, sizeof(jump)) != 0 || bytes[14] != 0x90 || bytes[15] != 0x90) return 0;
    memcpy(&found, bytes + SHELL_UPDATE_CHAIN_TARGET_OFFSET, sizeof(found));
    if (found < 0x10000u || found == entry) return 0;
    *target = found;
    return 1;
}

int shell_update_chain_validate(const uint8_t bytes[SHELL_UPDATE_CHAIN_BYTES], uintptr_t entry, uintptr_t expectedTarget) {
    uintptr_t found = 0;
    return expectedTarget >= 0x10000u && shell_update_chain_decode_target(bytes, entry, &found) && found == expectedTarget;
}

int shell_update_chain_swap(uintptr_t entry, uintptr_t expectedTarget, uintptr_t replacementTarget, uintptr_t *observed) {
#if defined(__x86_64__)
    if (!observed || !shell_update_chain_target_is_atomic(entry) || expectedTarget < 0x10000u || replacementTarget < 0x10000u || expectedTarget == replacementTarget || entry == replacementTarget) return 0;
    volatile uint64_t *slot = (volatile uint64_t *)(entry + SHELL_UPDATE_CHAIN_TARGET_OFFSET);
    uint64_t actual = expectedTarget;
    __asm__ volatile("lock cmpxchgq %2, %1" : "+a"(actual), "+m"(*slot) : "r"((uint64_t)replacementTarget) : "memory", "cc");
    *observed = (uintptr_t)actual;
    return actual == expectedTarget;
#else
    (void)entry;
    (void)expectedTarget;
    (void)replacementTarget;
    if (observed) *observed = 0;
    return 0;
#endif
}
