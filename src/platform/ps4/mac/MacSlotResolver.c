#include "MacSlotResolver.h"

#include <string.h>

int winshipping_mac_slot_resolve(const WinshippingMacSlotRegion *regions, size_t regionCount, uintptr_t getter, uintptr_t *slot) {
    if (slot) *slot = 0u;
    if (!regions || !slot || !getter || !regionCount || regionCount > WINSHIPPING_MAC_SLOT_MAX_REGIONS) return WINSHIPPING_MAC_SLOT_INVALID_ARGUMENT;

    size_t scanned = 0u;
    uintptr_t candidate = 0u;
    unsigned int candidateCount = 0u;
    for (size_t index = 0u; index < regionCount; ++index) {
        const uintptr_t begin = regions[index].begin;
        const size_t size = regions[index].size;
        if (!begin || !size || size > UINTPTR_MAX - begin) return WINSHIPPING_MAC_SLOT_INVALID_REGION;
        if (size > WINSHIPPING_MAC_SLOT_MAX_SCAN_BYTES - scanned) return WINSHIPPING_MAC_SLOT_SCAN_LIMIT;
        scanned += size;

        const uintptr_t end = begin + size;
        if (begin > UINTPTR_MAX - (sizeof(uintptr_t) - 1u)) return WINSHIPPING_MAC_SLOT_INVALID_REGION;
        const uintptr_t first = (begin + sizeof(uintptr_t) - 1u) & ~((uintptr_t)sizeof(uintptr_t) - 1u);
        if (first > end || end - first < sizeof(uintptr_t)) continue;
        for (uintptr_t address = first; address <= end - sizeof(uintptr_t); address += sizeof(uintptr_t)) {
            uintptr_t value = 0u;
            memcpy(&value, (const void *)address, sizeof(value));
            if (value != getter) continue;
            candidate = address;
            if (++candidateCount > WINSHIPPING_MAC_SLOT_MAX_CANDIDATES) return WINSHIPPING_MAC_SLOT_AMBIGUOUS;
        }
    }
    if (!candidateCount) return WINSHIPPING_MAC_SLOT_NOT_FOUND;
    *slot = candidate;
    return WINSHIPPING_MAC_SLOT_FOUND;
}
