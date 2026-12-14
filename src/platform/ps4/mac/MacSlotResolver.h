#ifndef WINSHIPPING_PS4_MAC_SLOT_RESOLVER_H
#define WINSHIPPING_PS4_MAC_SLOT_RESOLVER_H

#include <stddef.h>
#include <stdint.h>

#define WINSHIPPING_MAC_SLOT_MAX_REGIONS 16u
#define WINSHIPPING_MAC_SLOT_MAX_SCAN_BYTES (64u * 1024u * 1024u)
#define WINSHIPPING_MAC_SLOT_MAX_CANDIDATES 1u

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WinshippingMacSlotRegion {
    uintptr_t begin;
    size_t size;
} WinshippingMacSlotRegion;

typedef enum WinshippingMacSlotResult {
    WINSHIPPING_MAC_SLOT_FOUND = 0,
    WINSHIPPING_MAC_SLOT_INVALID_ARGUMENT = -1,
    WINSHIPPING_MAC_SLOT_INVALID_REGION = -2,
    WINSHIPPING_MAC_SLOT_SCAN_LIMIT = -3,
    WINSHIPPING_MAC_SLOT_AMBIGUOUS = -4,
    WINSHIPPING_MAC_SLOT_NOT_FOUND = -5
} WinshippingMacSlotResult;

/* The caller must supply only mapped, read-only regions owned by one verified title module and a verified executable libSceNet getter. */
int winshipping_mac_slot_resolve(const WinshippingMacSlotRegion *regions, size_t regionCount, uintptr_t getter, uintptr_t *slot);

#ifdef __cplusplus
}
#endif

#endif
